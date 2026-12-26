#ifdef _WIN32
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#endif
#include "lan_session.h"
#include "scene_manager.h"
#include <algorithm>
#include <array>
#include <optional>
#include <charconv>
#include <cmath>
#include <vector>

namespace {
#ifdef _WIN32
using Socket=SOCKET;
using Length=int;
constexpr auto invalid=INVALID_SOCKET;
void closeSocket(Socket s) { closesocket(s); }
bool pending() { return WSAGetLastError()==WSAEWOULDBLOCK; }
bool nonblocking(Socket s) { u_long yes=1; return ioctlsocket(s,FIONBIO,&yes)==0; }
#else
using Socket=int;
using Length=socklen_t;
constexpr auto invalid=-1;
void closeSocket(Socket s) { close(s); }
bool pending() { return errno==EAGAIN || errno==EWOULDBLOCK || errno==EINPROGRESS || errno==EINTR; }
bool nonblocking(Socket s) { return fcntl(s,F_SETFL,fcntl(s,F_GETFL,0)|O_NONBLOCK)==0; }
#endif
constexpr int sendFlags=
#ifdef MSG_NOSIGNAL
    MSG_NOSIGNAL;
#else
    0;
#endif
bool configure(Socket s) {
    if (s==invalid || !nonblocking(s)) return false;
    const int yes=1;
#ifdef SO_NOSIGPIPE
    setsockopt(s,SOL_SOCKET,SO_NOSIGPIPE,reinterpret_cast<const char*>(&yes),sizeof yes);
#endif
    setsockopt(s,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&yes),sizeof yes);
    return true;
}
bool local(in_addr a) {
    const auto ip=ntohl(a.s_addr);
    return ip>>24==127 || ip>>24==10 || ip>>20==0xac1 || ip>>16==0xc0a8 || ip>>16==0xa9fe;
}
std::string ipText(in_addr a) {
    char ip[INET_ADDRSTRLEN]{};
    return inet_ntop(AF_INET,&a,ip,sizeof ip) ? ip : "";
}
std::string localAddress() {
    char hostname[256]{};
    std::string result="127.0.0.1";
    addrinfo hints{},*list=nullptr;
    hints.ai_family=AF_INET;
    if (gethostname(hostname,sizeof hostname-1)==0 && !getaddrinfo(hostname,nullptr,&hints,&list)) {
        for (auto* i=list;i;i=i->ai_next) {
            const auto ip=reinterpret_cast<sockaddr_in*>(i->ai_addr)->sin_addr;
            if (local(ip) && ntohl(ip.s_addr)>>24!=127) { result=ipText(ip); break; }
        }
        freeaddrinfo(list);
    }
    return result;
}

using Bytes=std::vector<unsigned char>;
constexpr int maxWidth=960,maxHeight=540;
constexpr size_t limit=maxWidth*maxHeight*2+16;
static_assert(GameSettings::ShortcutCount==5);
constexpr unsigned char hello[]={'H','A','I','N',3};
// Opcodes 0..2 are frame acknowledgement and clicks, 3..7 are the village shortcuts.
constexpr Uint8 hover=8,leave=9,zoomIn=10,zoomOut=11,pan=16;
void append(Bytes& b, unsigned value) {
    b.push_back(static_cast<unsigned char>(value>>8));
    b.push_back(static_cast<unsigned char>(value));
}
unsigned word(const unsigned char* p) { return 256u*p[0]+p[1]; }
SDL_FRect viewport(int w,int h,int x,int y) {
    const float k=std::min(float(w)/x,float(h)/y);
    return {(w-x*k)/2,(h-y*k)/2,x*k,y*k};
}
}

struct LanSession::Link {
    State status=Closed;
    Socket listener=invalid,peer=invalid;
    bool server=false, connecting=false, inFlight=false, combat=false;
    std::string address;
    Uint64 last=0, next=0;
    Bytes input,output;
    std::vector<Uint16> pixels;
    size_t sent=0;
    int width=0,height=0;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
    std::optional<SDL_FPoint> press, cursor;
    unsigned camera=0;
    unsigned char button=0;
#ifdef _WIN32
    WSADATA data{};
    bool initialized=WSAStartup(MAKEWORD(2,2),&data)==0;
    ~Link() { stop(); if (initialized) WSACleanup(); }
#else
    ~Link() { stop(); }
#endif
    bool stop() {
        if (listener!=invalid) closeSocket(listener);
        if (peer!=invalid) closeSocket(peer);
        peer=listener=invalid;
        status=Failed;
        return false;
    }
    bool ready() {
#ifndef _WIN32
        if (peer>=FD_SETSIZE) return stop();
#endif
        fd_set writes,errors;
        FD_ZERO(&writes); FD_ZERO(&errors);
        FD_SET(peer,&writes); FD_SET(peer,&errors);
        timeval timeout{};
        const int n=select(static_cast<int>(peer)+1,nullptr,&writes,&errors,&timeout);
        if (!n) return false;
        int code=0;
        Length size=sizeof code;
        if (n<0 || FD_ISSET(peer,&errors) ||
            getsockopt(peer,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&code),&size) || code) return stop();
        connecting=false;
        return true;
    }
    void flush() {
        if (sent==output.size()) return;
        const int n=static_cast<int>(send(peer,reinterpret_cast<const char*>(output.data()+sent),
                                          static_cast<int>(output.size()-sent),sendFlags));
        if (n<0 && pending()) return;
        if (n<=0) { stop(); return; }
        sent+=n;
        if (sent==output.size()) { sent=0; output.clear(); }
    }
    void receive() {
        std::array<unsigned char,32768> buf;
        const size_t cap=server ? 1024 : limit;
        while (input.size()<cap) {
            const int size=static_cast<int>(std::min(buf.size(),cap-input.size()));
            const int n=static_cast<int>(recv(peer,reinterpret_cast<char*>(buf.data()),size,0));
            if (n<0 && pending()) return;
            if (n<=0) { stop(); return; }
            input.insert(input.end(),buf.begin(),buf.begin()+n);
            if (n<size) break;
        }
    }
    void orders(SceneManager& game,int w,int h);
};

LanSession::LanSession():link(std::make_unique<Link>()) {}
LanSession::~LanSession()=default;
LanSession::State LanSession::state() const { return link->status; }
bool LanSession::combatMusic() const { return link->status==Playing && link->combat; }
std::string LanSession::address() const { return link->address; }

bool LanSession::host(unsigned short port) {
    link=std::make_unique<Link>();
    auto& l=*link;
    l.server=true;
    l.listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    sockaddr_in a{};
    a.sin_family=AF_INET;
    a.sin_port=htons(port);
    Length size=sizeof a;
    if (!configure(l.listener) || bind(l.listener,reinterpret_cast<sockaddr*>(&a),size) ||
        listen(l.listener,1) || getsockname(l.listener,reinterpret_cast<sockaddr*>(&a),&size)) return l.stop();
    l.address=localAddress()+":"+std::to_string(ntohs(a.sin_port));
    l.status=Listening;
    return true;
}

bool LanSession::join(const std::string& address) {
    link=std::make_unique<Link>();
    auto& l=*link;
    sockaddr_in a{};
    a.sin_family=AF_INET;
    const auto colon=address.find(':');
    unsigned short port=37241;
    if (colon!=std::string::npos) {
        const auto* end=address.data()+address.size();
        const auto r=std::from_chars(address.data()+colon+1,end,port);
        if (r.ec!=std::errc{} || r.ptr!=end || !port) return l.stop();
    }
    const auto ip=address.substr(0,colon);
    if (inet_pton(AF_INET,ip=="localhost" ? "127.0.0.1" : ip.c_str(),&a.sin_addr)!=1 ||
        !local(a.sin_addr)) return l.stop();
    a.sin_port=htons(port);
    l.peer=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (!configure(l.peer)) return l.stop();
    l.connecting=connect(l.peer,reinterpret_cast<sockaddr*>(&a),sizeof a)!=0;
    if (l.connecting && !pending()) return l.stop();
    l.output.assign(std::begin(hello),std::end(hello));
    l.status=Waiting;
    l.last=SDL_GetTicks();
    l.address=address;
    return true;
}

void LanSession::approve() {
    auto& l=*link;
    if (l.status!=Request) return;
    l.output.assign(std::begin(hello),std::end(hello));
    l.last=SDL_GetTicks();
    l.status=Playing;
}

void LanSession::poll(SceneManager* game,int w,int h) {
    auto& l=*link;
    if (l.status==Listening) {
        sockaddr_in a{};
        Length size=sizeof a;
        l.peer=accept(l.listener,reinterpret_cast<sockaddr*>(&a),&size);
        if (l.peer==invalid) { if (!pending()) l.stop(); return; }
        if (!local(a.sin_addr) || !configure(l.peer)) { l.stop(); return; }
        closeSocket(l.listener);
        l.listener=invalid;
        l.address=ipText(a.sin_addr);
        l.last=SDL_GetTicks();
        l.status=Waiting;
    }
    if (l.status==Failed || l.status==Closed) return;
    if (SDL_GetTicks()-l.last>(l.status==Playing || l.connecting ? 12000u : 60000u)) { l.stop(); return; }
    if (l.connecting && !l.ready()) return;
    // Coalesce high-rate pointer events to one position per guest tick.
    if (l.cursor && l.output.size()<256) {
        const auto p=*l.cursor;
        if (p.x<0) l.output.push_back(leave);
        else {
            l.output.push_back(hover);
            append(l.output,unsigned(p.x*65535));
            append(l.output,unsigned(p.y*65535));
        }
        l.cursor.reset();
    }
    l.flush();
    if (l.status==Failed) return;
    l.receive();
    if (l.status==Failed) return;
    if (l.status==Waiting && l.input.size()>=sizeof hello) {
        if (!std::equal(std::begin(hello),std::end(hello),l.input.begin())) { l.stop(); return; }
        l.input.erase(l.input.begin(),l.input.begin()+sizeof hello);
        l.status=l.server ? Request : Playing;
        l.last=SDL_GetTicks();
    }
    if (l.status==Request && !l.input.empty()) { l.stop(); return; }
    if (l.status==Playing && l.server && game) l.orders(*game,w,h);
}

// Send changed spans of RGB565 pixels. One outstanding frame at a time keeps a
// slow link from accumulating seconds of stale frames. No desktop capture.
void LanSession::publish(SDL_Renderer* renderer,bool combat) {
    auto& l=*link;
    if (!l.server || l.status!=Playing || !l.output.empty() || l.inFlight || SDL_GetTicks()<l.next) return;
    l.next=SDL_GetTicks()+83;
    using Surface=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>;
    Surface capture(SDL_RenderReadPixels(renderer,nullptr),SDL_DestroySurface);
    if (!capture) return;
    if (capture->w>maxWidth || capture->h>maxHeight) {
        const auto fit=viewport(maxWidth,maxHeight,capture->w,capture->h);
        capture.reset(SDL_ScaleSurface(capture.get(),std::max(1,int(fit.w)),std::max(1,int(fit.h)),SDL_SCALEMODE_NEAREST));
        if (!capture) return;
    }
    Surface rgb(SDL_ConvertSurface(capture.get(),SDL_PIXELFORMAT_RGB565),SDL_DestroySurface);
    if (!rgb) return;
    const int w=rgb->w,h=rgb->h;
    const auto count=static_cast<size_t>(w*h);
    auto& data=l.output;
    append(data,w); append(data,h);
    append(data,0); append(data,0);
    if (l.width!=w || l.height!=h) {
        l.width=w; l.height=h;
        l.pixels.assign(count,0);
    }
    // A block starts with a 15-bit length. High bit means reuse previous pixels.
    for (int y=0;y<h;++y) {
        const auto* src=reinterpret_cast<const Uint16*>(static_cast<const Uint8*>(rgb->pixels)+y*rgb->pitch);
        auto* prev=l.pixels.data()+y*w;
        for (int x=0;x<w;) {
            const int start=x;
            const bool same=src[x]==prev[x];
            while (x<w && (src[x]==prev[x])==same) ++x;
            append(data,(same?32768:0)+(x-start));
            if (!same) for (int i=start;i<x;++i) append(data,prev[i]=src[i]);
        }
    }
    if (data.size()>8+count*2) {
        data.resize(8);
        for (auto pixel:l.pixels) append(data,pixel);
        data[4]=1;
    }
    // Send only the battle cue. Guests mix the music locally at their own volume.
    if (combat) data[4]|=2;
    const auto size=data.size()-8;
    data[5]=Uint8(size>>16); data[6]=Uint8(size>>8); data[7]=Uint8(size);
    l.inFlight=true;
    l.flush();
}

void LanSession::display(SDL_Renderer* renderer,int w,int h) {
    auto& l=*link;
    SDL_SetRenderDrawColor(renderer,12,22,34,255);
    SDL_RenderClear(renderer);
    auto& data=l.input;
    if (l.status!=Playing || l.server) return;
    if (data.size()>=8) {
        const int x=word(data.data()),y=word(data.data()+2);
        const size_t size=65536u*data[5]+word(data.data()+6);
        const bool raw=(data[4]&1)!=0;
        if (!x || !y || x>maxWidth || y>maxHeight || data[4]>3 || size>size_t(x*y*2) || size%2 ||
            (raw && size!=size_t(x*y*2))) { l.stop(); return; }
        if (data.size()>=8+size) {
            if (l.width!=x || l.height!=y) {
                l.texture.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB565,SDL_TEXTUREACCESS_STREAMING,x,y));
                if (!l.texture) { l.stop(); return; }
                SDL_SetTextureScaleMode(l.texture.get(),SDL_SCALEMODE_NEAREST);
                l.pixels.assign(x*y,0);
                l.width=x; l.height=y;
            }
            size_t i=0;
            for (size_t p=8;p<8+size;) {
                const auto block=raw ? 1u : word(data.data()+p);
                if (!raw) p+=2;
                const auto n=block&32767u;
                if (!n || i+n>l.pixels.size()) { l.stop(); return; }
                if (block&32768u) i+=n;
                else {
                    if (p+2*n>8+size) { l.stop(); return; }
                    for (unsigned j=0;j<n;++j,p+=2) l.pixels[i++]=Uint16(word(data.data()+p));
                }
            }
            if (i!=l.pixels.size()) { l.stop(); return; }
            SDL_UpdateTexture(l.texture.get(),nullptr,l.pixels.data(),2*x);
            l.combat=(data[4]&2)!=0;
            data.erase(data.begin(),data.begin()+8+size);
            l.output.push_back(0);
            l.last=SDL_GetTicks();
            l.flush();
        }
    }
    if (l.texture) {
        const auto dest=viewport(w,h,l.width,l.height);
        SDL_RenderTexture(renderer,l.texture.get(),nullptr,&dest);
    }
}

void LanSession::control(const SDL_Event& e,int w,int h,const GameSettings& settings) {
    auto& l=*link;
    if (l.server || l.status!=Playing || !l.texture || w<=0 || h<=0) return;
    if (e.type==SDL_EVENT_WINDOW_FOCUS_LOST || e.type==SDL_EVENT_WINDOW_MOUSE_LEAVE) {
        l.cursor=SDL_FPoint{-1,-1};
        if (e.type==SDL_EVENT_WINDOW_FOCUS_LOST) {
            l.press.reset();
            if (l.camera) l.output.push_back(pan);
            l.camera=0;
        }
        return;
    }
    if (e.type==SDL_EVENT_KEY_UP || e.type==SDL_EVENT_KEY_DOWN) {
        if (e.key.repeat || (e.type==SDL_EVENT_KEY_DOWN && (e.key.mod & (SDL_KMOD_CTRL|SDL_KMOD_ALT|SDL_KMOD_GUI)))) return;
        const bool down=e.type==SDL_EVENT_KEY_DOWN;
        if (down && l.output.size()>256) return;
        const auto& bindings=settings.camera;
        const auto direction=std::find(bindings.begin(),bindings.end(),e.key.scancode);
        if (direction!=bindings.end()) {
            const unsigned flag=1u<<(direction-bindings.begin());
            const unsigned next=down ? l.camera|flag : l.camera&~flag;
            if (next!=l.camera) l.output.push_back(Uint8(pan+next));
            l.camera=next;
        } else if (down) {
            const auto action=settings.shortcut(e.key.scancode);
            if (action!=GameSettings::ShortcutCount) l.output.push_back(Uint8(3+action));
        }
        return;
    }
    const auto bounds=viewport(w,h,l.width,l.height);
    if (e.type==SDL_EVENT_MOUSE_MOTION && !l.press) {
        const SDL_FPoint point{e.motion.x,e.motion.y};
        l.cursor=SDL_PointInRectFloat(&point,&bounds)
            ? SDL_FPoint{(point.x-bounds.x)/bounds.w,(point.y-bounds.y)/bounds.h}
            : SDL_FPoint{-1,-1};
        return;
    }
    if (l.output.size()>256) return;
    if (e.type==SDL_EVENT_MOUSE_WHEEL) {
        const SDL_FPoint point{e.wheel.mouse_x,e.wheel.mouse_y};
        if (!e.wheel.y || !SDL_PointInRectFloat(&point,&bounds)) return;
        l.output.push_back(e.wheel.y>0 ? zoomIn : zoomOut);
        append(l.output,unsigned((point.x-bounds.x)/bounds.w*65535));
        append(l.output,unsigned((point.y-bounds.y)/bounds.h*65535));
        return;
    }
    if ((e.type!=SDL_EVENT_MOUSE_BUTTON_DOWN && e.type!=SDL_EVENT_MOUSE_BUTTON_UP) ||
        (e.button.button!=SDL_BUTTON_LEFT && e.button.button!=SDL_BUTTON_RIGHT)) return;
    l.cursor.reset();
    SDL_FPoint point{(e.button.x-bounds.x)/bounds.w,(e.button.y-bounds.y)/bounds.h};
    if (e.type==SDL_EVENT_MOUSE_BUTTON_DOWN) {
        l.button=e.button.button;
        l.press.reset();
        if (point.x>=0 && point.x<1 && point.y>=0 && point.y<1) l.press=point;
    } else if (l.press && e.button.button==l.button) {
        l.output.push_back(l.button==SDL_BUTTON_LEFT ? 1 : 2);
        for (float v:{l.press->x,l.press->y,point.x,point.y}) append(l.output,unsigned(std::clamp(v,0.f,1.f)*65535));
        l.press.reset();
    }
}

void LanSession::Link::orders(SceneManager& game,int w,int h) {
    // Whitelist game commands. Never dispatch into the application event queue.
    size_t i=0;
    for (int n=0;n<8 && i<input.size() && !game.menuRequested;++n) {
        const unsigned op=input[i++];
        SDL_Event e{};
        if (!op) {
            if (!inFlight) { stop(); return; }
            inFlight=false;
            last=SDL_GetTicks();
        } else if (op==leave) {
            e.type=SDL_EVENT_WINDOW_MOUSE_LEAVE;
            game.handleEvent(e);
        } else if (op>=pan && op<pan+16) {
            game.guestPan=op-pan;
        } else if (op<=2 || op==hover || op==zoomIn || op==zoomOut) {
            if (input.size()-i<(op<=2 ? 8u : 4u)) { --i; break; }
            auto point=[&] {
                const auto* p=input.data()+i;
                i+=4;
                return SDL_FPoint{word(p)*float(w)/65536.f,word(p+2)*float(h)/65536.f};
            };
            const auto from=point();
            if (op==hover) {
                e.type=SDL_EVENT_MOUSE_MOTION;
                e.motion.x=from.x; e.motion.y=from.y;
                game.handleEvent(e);
                continue;
            }
            if (op==zoomIn || op==zoomOut) {
                e.type=SDL_EVENT_MOUSE_WHEEL;
                e.wheel.y=op==zoomIn ? 1.f : -1.f;
                e.wheel.mouse_x=from.x; e.wheel.mouse_y=from.y;
                game.handleEvent(e);
                continue;
            }
            const auto to=point();
            e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
            e.button.down=true;
            e.button.button=op==1 ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;
            e.button.x=from.x; e.button.y=from.y;
            game.handleEvent(e);
            if (from.x!=to.x || from.y!=to.y) {
                SDL_Event motion{};
                motion.type=SDL_EVENT_MOUSE_MOTION;
                motion.motion.x=to.x; motion.motion.y=to.y;
                motion.motion.xrel=to.x-from.x; motion.motion.yrel=to.y-from.y;
                motion.motion.state=op==1 ? SDL_BUTTON_LMASK : SDL_BUTTON_RMASK;
                game.handleEvent(motion);
            }
            e.type=SDL_EVENT_MOUSE_BUTTON_UP;
            e.button.down=false;
            e.button.x=to.x; e.button.y=to.y;
            game.handleEvent(e);
        } else if (op-3<game.settings.shortcuts.size()) {
            e.type=SDL_EVENT_KEY_DOWN;
            e.key.scancode=game.settings.shortcuts[op-3];
            e.key.key=SDL_GetKeyFromScancode(e.key.scancode,SDL_KMOD_NONE,false);
            e.key.down=true;
            game.handleEvent(e);
        } else { stop(); return; }
    }
    input.erase(input.begin(),input.begin()+i);
}
