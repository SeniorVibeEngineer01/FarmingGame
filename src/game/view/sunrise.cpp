#include "sunrise.h"
#include "engine/view/roster_timing.h"
#include "engine/view/sprite_sequence.h"
#include "game/view/friendly_gestures.h"
#include "game/view/village_levels_art.h"
#include "game/model/tile_model.h"
#include "game/view/terrain_art.h"
#include <SDL3_image/SDL_image.h>
#include <array>
#include <cmath>
#include <numbers>
#include <random>

namespace {
// Camera and sun in tile units. +Z points along the river, Y is elevation.
constexpr int width=960,height=540,horizon=208;
constexpr float focal=750, eye=5.1f, sunX=209, sunY=124;
constexpr float sunSlope=(horizon-sunY)/focal, sunSide=(sunX-width*.5f)/focal;
constexpr int originX=131,originZ=330;

struct Light {
    float r,g,b;
    Light operator+(Light c) const {return {r+c.r,g+c.g,b+c.b};}
    Light operator*(float s) const {return {r*s,g*s,b*s};}
    Light operator*(Light c) const {return {r*c.r,g*c.g,b*c.b};}
    Uint32 rgba() const {
        const auto channel=[](float c){return Uint32(std::clamp(c,0.f,255.f)+.5f);};
        return (channel(r)<<24)|(channel(g)<<16)|(channel(b)<<8)|255u;
    }
};
constexpr Light sunlight{255,182,89};
float unit(float a){return std::clamp(a,0.f,1.f);}
float sq(float a){return a*a;}
Light mix(Light a,Light b,float f){return a*(1-f)+b*f;}
Light color(SDL_Color c){return {float(c.r),float(c.g),float(c.b)};}
float noise(int x,int y) {
    Uint32 h=Uint32(x)*0xd8163841u+Uint32(y)*0xcb1ab31fu;
    h=(h^(h>>16))*0x7feb352du;
    return float((h^(h>>15))&65535)/65535;
}

// Read the same native cells used by the village renderer. Keep just the
// selected texels, not the full building and character animation sheets.
struct Sprite {
    int w=0,h=0;
    std::vector<SDL_Color> pixels;
    SDL_Color at(int x,int y) const {
        if (x<0 || y<0 || x>=w || y>=h) return {};
        return pixels[y*w+x];
    }
    void read(SDL_Surface* sheet,SDL_Rect src) {
        if (!sheet || src.x<0 || src.y<0 || src.x+src.w>sheet->w || src.y+src.h>sheet->h) {
            SDL_Log("Missing menu sprite at %d,%d",src.x,src.y);
            return;
        }
        w=src.w;
        h=src.h;
        pixels.resize(w*h);
        for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
            auto& c=pixels[y*w+x];
            SDL_ReadSurfacePixel(sheet,src.x+x,src.y+y,&c.r,&c.g,&c.b,&c.a);
        }
    }
    template<std::size_t N>
    void read(const std::array<std::string_view,N>& shape) {
        w=int(shape.front().size());
        h=int(N);
        for (const auto& row:shape) for (char p:row)
            pixels.push_back(p=='.' ? SDL_Color{} : TerrainArt::paint(p,false));
    }
};

auto load(const char* path) {
    return std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>{
        IMG_Load(getAssetPath(path).c_str()),SDL_DestroySurface};
}

constexpr int hallLevel=10;
constexpr int flagHeight=VillageLevelsArt::hallFlag(hallLevel,false,0).h;
constexpr int hallHeight=int(VillageLevelsArt::cells[StrategyCampaign::Hall].h);
constexpr float hallZ=20.25f, pathZ=13.5f;

struct Scenery {
    Sprite peaks,hall,tower,barracks,flowers,stone;
    std::array<Sprite,6> trees;

    Scenery() {
        using C=StrategyCampaign;
        peaks.read(load("assets/sunrise.png").get(),{0,0,512,136});
        {
            auto sheet=load("assets/village_motion.png");
            const auto building=[&](Sprite& sprite,C::Kind kind,int rank) {
                const auto cell=VillageLevelsArt::source(kind,false,rank);
                sprite.read(sheet.get(),{int(cell.x),int(cell.y),int(cell.w),int(cell.h)});
            };
            building(hall,C::Hall,hallLevel);
            building(tower,C::Tower,6);
            building(barracks,C::Workshop,8);
        }
        auto forest=load("assets/village_trees.png");
        for (int i=0;i<6;++i) trees[i].read(forest.get(),{i*24,0,24,24});
        flowers.read(TerrainArt::flowers);
        stone.read(TerrainArt::stone);
    }
};

Light sky(const Sprite& art,int x,int y) {
    const float h=unit(float(y)/horizon);
    const float d2=sq(x-sunX)+sq(y-sunY);
    auto c=mix({44,71,138},{252,156,132},unit(h*1.35f));
    c=mix(c,{255,211,149},unit((h-.42f)*2.1f));
    const auto cloud=art.at(x*512/width,100+(y-18)/3);
    if (y>=18 && y<123 && cloud.a) c=mix(c,color(cloud),.71f);
    const auto ridge=art.at(x*512/width,std::clamp(99+(y-horizon)/2,0,99));
    if (ridge.a) {
        c=mix(color(ridge),{255,171,132},.19f+unit((y-135)/90.f)*.21f);
    } else if (d2<sq(22)) c={380,337,245};
    c=mix(c,{142,125,155},unit((y-horizon+28)/30.f)*.83f);
    return c+sunlight*(.49f/(1+d2/1850)+.13f/(1+d2/25000));
}

float lane(float z) {
    return 6.7f-.35f*(17.4f-z)-.75f*std::sin(std::max(0.f,17.4f-z)*.47f);
}

struct Object {
    float x,z,size;
    const Sprite* sprite;
    bool building=false;
};

// Build the sun visibility field once. Heights and the shoreline come from
// TileModel, so the two banks and the cast shadows use the same surface.
struct Valley {
    static constexpr int farZ=94, density=6, stride=144*density;
    struct Sample {float altitude=0,shadow=0,local=0; Light albedo{};};
    std::vector<Sample> map=std::vector<Sample>(stride*(farZ*density+1));
    std::vector<Object> objects;
    Sample& at(float x,float z) {
        return map[std::clamp(int(z*density+.5f),0,farZ*density)*stride+
                   std::clamp(int((72+x)*density+.5f),0,stride-1)];
    }
    explicit Valley(const Scenery& art) {
        TileModel world({});
        for (int j=0;j<=farZ*density;++j) for (int i=0;i<stride;++i) {
            const float x=float(i)/density-72,z=float(j)/density;
            if (std::abs(x)>z*.66f+4) continue;
            const auto tile=TileModel::tileToWorld(originX+x,originZ+z);
            const auto biome=world.getBiomeAtWorld(tile.x,tile.y);
            if (TileModel::isWaterBiome(biome)) continue;
            float h=world.getElevationAtWorld(tile.x,tile.y);
            // Filter sub-tile steps at the shoreline before projecting the bank.
            if (h<1.6f) {
                for (auto offset : {SDL_FPoint{.5f,0},SDL_FPoint{-.5f,0},SDL_FPoint{0,.5f},SDL_FPoint{0,-.5f}}) {
                    const auto p=TileModel::tileToWorld(originX+x+offset.x,originZ+z+offset.y);
                    h+=std::min(1.6f,world.getElevationAtWorld(p.x,p.y));
                }
                h/=5;
            }
            if (h<.22f) continue;
            auto& p=map[j*stride+i];
            p.altitude=.08f*unit((h-.22f)*1.6f)+h*.036f;
            const int band=std::clamp(int(h/14),0,4);
            p.albedo=mix(color(TerrainArt::terraces[int(biome)-int(Biome::SAND)][band]),
                         color(TerrainArt::terraces[0][band]),unit(1.25f-h*.25f));
            if (z<20.25f && x>1) {
                const float path=unit((.77f-std::abs(x-lane(z)))*4+.4f*noise(i,j));
                const auto dirt=TerrainArt::terraces[int(Biome::DIRT)-int(Biome::SAND)][band];
                p.albedo=mix(p.albedo,color(dirt),path);
            }
            p.albedo=p.albedo*((.92f+.16f*noise(i,j))*TerrainArt::grain(i,j)/255.f);
        }
        const auto& tree=art.trees;
        objects={{lane(hallZ),hallZ,4.75f,&art.hall,true},
                 {11.6f,22.f,4.15f,&art.tower,true},
                 {5.4f,23.f,3.55f,&art.barracks,true},
                 {-9.55f,15.7f,3.45f,&tree[0]},{-9.15f,17.75f,2.7f,&tree[3]},
                 {6.6f,10.f,3.7f,&tree[0]},{6.7f,12.3f,2.4f,&tree[5]},{4.2f,20.2f,2.4f,&tree[0]},
                 {11.f,19.5f,2.7f,&tree[3]},{11.7f,20.5f,2.f,&tree[0]},{2.5f,25.f,3.2f,&tree[1]},
                 {lane(12)+1.f,12,.44f,&art.flowers},{lane(13)-1.12f,13,.29f,&art.flowers}};
        for (int z=9;z<farZ;++z) for (int x=-64;x<=64;++x) {
            const float u=x+noise(x,z),v=z+noise(z,x);
            if (std::abs(u)>.66f*v || !at(u,v).altitude) continue;
            const float a=noise(x+11,z-8),b=noise(x-19,z-17);
            const auto biome=world.getBiome(int(originX+u+.5f),int(originZ+v+.5f));
            if (v<20.25f && std::abs(u-lane(v))<.8f) continue;
            const bool grove=v>34 || u<0 || u>14;
            if (grove && v>13 && a<(biome==Biome::FOREST?.38f:.17f) && at(u,v).altitude>.18f) {
                const int species=a<.06f ? 5 : b<.18f ? 2 : b<.4f ? 4 : b<.55f ? 3 : 0;
                objects.push_back({u,v,1.3f+b*2.7f,&tree[species]});
            } else if (z<32 && a<.35f && at(u,v).altitude>.1f) {
                objects.push_back({u,v,.13f+.21f*b,a<.14f ? &art.stone : &art.flowers});
            }
        }
        std::erase_if(objects,[&](const Object& obj) { return !at(obj.x,obj.z).altitude; });
        for (const auto& obj:objects) {
            const auto& s=*obj.sprite;
            if (obj.size<1 || !s.h) continue;
            if (obj.building) {
                // Inverse-square falloff from the lit doorways.
                for (int j=-18;j<=18;++j) for (int i=-18;i<=18;++i) {
                    const float dx=float(i)/density,dz=float(j)/density;
                    auto& p=at(obj.x+dx,obj.z+dz);
                    const float dy=p.altitude-at(obj.x,obj.z).altitude-.8f;
                    p.local+=std::max(0.f,1/(sq(dx)+sq(dz)+sq(dy)+.15f)-.10f);
                }
            }
            // Project the exact sprite silhouette away from the rising sun.
            for (float dz=0;dz<obj.size/sunSlope && dz<obj.z;dz+=1.f/density) {
                const float z=obj.z-dz;
                const float mid=obj.x-dz*sunSide;
                const float span=obj.size*s.w/s.h;
                for (float x=mid-span*.5f;x<mid+span*.5f;x+=1.f/density) {
                    auto& p=at(x,z);
                    const auto h=p.altitude+dz*sunSlope-at(obj.x,obj.z).altitude;
                    if (h>=0 && h<obj.size && s.at(int(((x-mid)/span+.5f)*s.w),s.h-1-int(h/obj.size*s.h)).a)
                        p.shadow=std::max(p.shadow,1-.029f*dz);
                }
            }
        }
    }
};

struct Pixel {
    Light light{};
    float depth=1000;
    bool water=false;
};

Light haze(Light lit,float x,float z) {
    const float mist=unit((z-13)*.017f);
    const float warm=1/(1+sq((x-sunX)/177));
    return mix(lit,mix({110,100,152},{255,171,111},warm),mist)+sunlight*(warm*.09f);
}

struct Stage {
    SDL_FPoint foot{};
    SDL_Rect hall{};
};

Light illuminate(const Sprite& src,int sx,int sy,float direction,int x,int y,int w,int h,int px,float z,bool building) {
    const auto sample=src.at(sx,sy);
    const float toward=unit(.5f+direction*(float(x)/w-.5f));
    const float rim=src.at(sx+int(direction),sy-1).a ? 0.f:1.f;
    const auto warm=unit((sample.r-sample.b)*.008f);
    const float sunlit=(.26f*toward+.26f*rim)*(1-.55f*y/h);
    auto lit=color(sample)*(Light{.75f,.68f,.85f}+Light{1.35f,.83f,.3f}*sunlit);
    lit=lit+sunlight*(sunlit*(.32f+rim*toward)+warm*warm*.23f);
    if (building && sample.r>234 && sample.g>157 && sample.b<148) lit=lit+sunlight*.47f;
    return haze(lit,float(px),z);
}

float exposure(int x,int y) {
    return 1-.85f*(sq((x-width*.5f)/width)+sq((y-height*.48f)/height));
}

// Reflect the same depth-tested geometry across the river plane. There is
// no separate painted reflection and no need to render the world per frame.
std::vector<Pixel> panorama(Stage& stage) {
    const Scenery art;
    Valley valley(art);
    const float xPath=lane(pathZ);
    stage.foot={std::floor(width*.5f+focal*xPath/pathZ),
                std::floor(horizon+focal*(eye-valley.at(xPath,pathZ).altitude)/pathZ)};
    std::vector<Pixel> view(width*height);
    for (int x=0;x<width;++x) {
        const int distant=horizon+int(eye*focal/Valley::farZ);
        for (int y=0;y<height;++y) {
            const bool water=y>distant;
            auto c=sky(art.peaks,x,water ? std::max(0,2*horizon-y):y);
            if (!water) c=mix(c,haze({},float(x),Valley::farZ),unit((y-horizon+24)/42.f));
            view[y*width+x]={c,1000,water};
        }
    }
    // Scan front to back. Only shade terrain that contributes to a new
    // screen row or to a previously visible stretch of water.
    std::array<int,width> edge{}, surface{};
    edge.fill(height);
    surface.fill(height);
    for (int j=8*Valley::density;j<=Valley::farZ*Valley::density;++j) {
        const float z=float(j)/Valley::density, scale=focal/z;
        const int plane=horizon+int(eye*scale);
        for (int x=0;x<width;++x) {
            const float u=(x-width*.5f)/scale;
            const auto& p=valley.at(u,z);
            const int top=horizon+int((eye-p.altitude)*scale);
            // Close the entire span up to the preceding depth sample. Near
            // the camera two adjacent samples can be several rows apart.
            const int bottom=edge[x];
            if (top<edge[x]) {
                if (!p.altitude) surface[x]=top;
                edge[x]=top;
            }
            const int reflected=std::min(height-1,2*plane-top);
            if (!p.altitude || (top>=bottom && reflected<surface[x])) continue;
            constexpr float d=1.f/Valley::density;
            const auto& east=valley.at(u+d,z);
            const auto& west=valley.at(u-d,z);
            const auto& north=valley.at(u,z+d);
            const auto& south=valley.at(u,z-d);
            const float dx=(east.altitude-west.altitude)/(2*d);
            const float dz=(north.altitude-south.altitude)/(2*d);
            const float diffuse=unit((sunSlope-dx*sunSide-dz)*3.3f/std::sqrt(1+dx*dx+dz*dz));
            float shadow=(p.shadow*4+east.shadow+west.shadow+north.shadow+south.shadow)/8;
            for (float r=.5f;r<12;r+=.5f)
                shadow=std::max(shadow,unit(6*(valley.at(u+sunSide*r,z+r).altitude-p.altitude-r*sunSlope)));
            const Light light=Light{.42f,.49f,.65f}+Light{2.3f,1.37f,.55f}*(diffuse*(1-shadow));
            const auto lit=haze(p.albedo*light+Light{160,77,20}*p.local,float(x),z);
            for (int y=top;y<bottom;++y) view[y*width+x]={lit,z,false};
            for (int y=std::max(plane+1,surface[x]);y<=reflected;++y) {
                auto& out=view[y*width+x];
                if (out.water && z<out.depth) out={lit,z,true};
            }
        }
    }

    for (const auto& obj:valley.objects) {
        const auto& src=*obj.sprite;
        if (!src.h) continue;
        const float scale=focal/obj.z;
        const int h=std::max(1,int(scale*obj.size)), w=std::max(1,h*src.w/src.h);
        const int left=int(width*.5f+scale*obj.x)-w/2;
        const int foot=horizon+int(scale*(eye-valley.at(obj.x,obj.z).altitude));
        const int plane=horizon+int(scale*eye);
        if (left>=width || left+w<=0 || foot-h>=height) continue;
        if (obj.sprite==&art.hall) stage.hall={left,foot-h,w,h};
        const float direction=left+w*.5f>sunX ? -1.f : 1.f;
        for (int y=0;y<h;++y) for (int x=std::max(0,-left);x<w && x+left<width;++x) {
            const int sx=x*src.w/w, sy=y*src.h/h;
            // The wind strip includes the tops of the turrets. Leave the sky
            // behind it intact when the cloth folds back across the mast.
            if (obj.sprite==&art.hall && sy<flagHeight) continue;
            if (!src.at(sx,sy).a) continue;
            const int px=x+left,py=foot-h+y;
            const auto lit=illuminate(src,sx,sy,direction,x,y,w,h,px,obj.z,obj.building);
            for (int line:{py,2*plane-py}) {
                if (line<0 || line>=height) continue;
                auto& out=view[line*width+px];
                // Reflections may only replace visible water, never dry land
                // or an object already drawn on the opposite bank.
                if (line!=py && !out.water) continue;
                if (obj.z<=out.depth+.25f) out={lit,obj.z,line!=py};
            }
        }
    }
    return view;
}

// Separable running box kernel. A short diffusion pass on highlights adds
// bloom to sunlit ridges and windows while leaving the menu itself crisp.
void soften(std::vector<Light>& input,int radius,std::vector<Light>& tmp,int w=width,int h=height) {
    const auto pass=[&](int count,int lines,int stride,int step) {
        for (int line=0;line<lines;++line) {
            const auto sample=[&](int i){return input[line*step+std::clamp(i,0,count-1)*stride];};
            Light sum{};
            for (int i=-radius;i<=radius;++i) sum=sum+sample(i);
            for (int i=0;i<count;++i) {
                tmp[line*step+i*stride]=sum*(1.f/(2*radius+1));
                sum=sum+sample(i+radius+1)+sample(i-radius)*-1;
            }
        }
        tmp.swap(input);
    };
    pass(w,h,1,w);
    pass(h,w,w,1);
}
// Preserve the pristine valley behind the two moving areas. Two extra rows
// and columns on each side supply both diffusion passes without a seam.
struct Patch {
    SDL_Rect box;
    std::vector<Light> base,work,tmp;
    std::vector<float> depth;

    Patch(SDL_Rect area,const std::vector<Pixel>& view,const std::vector<Light>& light) {
        const SDL_Rect screen{0,0,width,height};
        SDL_GetRectIntersection(&area,&screen,&box);
        base.resize(box.w*box.h);
        tmp.resize(base.size());
        depth.resize(base.size());
        for (int y=0;y<box.h;++y) for (int x=0;x<box.w;++x) {
            const int i=y*box.w+x, j=(box.y+y)*width+box.x+x;
            base[i]=light[j];
            depth[i]=view[j].depth;
        }
    }

    void reset() { work=base; }

    void stamp(const Sprite& src,SDL_Rect dest,bool flip,bool roof=false) {
        SDL_Rect area;
        if (!src.w || !SDL_GetRectIntersection(&box,&dest,&area)) return;
        const float z=roof ? hallZ : pathZ;
        for (int py=area.y;py<area.y+area.h;++py) {
            const int y=py-dest.y, sy=y*(roof ? hallHeight : src.h)/dest.h;
            if (sy>=src.h) break;
            for (int px=area.x;px<area.x+area.w;++px) {
                const int i=(py-box.y)*box.w+px-box.x;
                if (depth[i]+.25f<z) continue;
                const int x=px-dest.x, u=x*src.w/dest.w, sx=flip ? src.w-1-u : u;
                if (!src.at(sx,sy).a) continue;
                work[i]=illuminate(src,sx,sy,flip ? 1.f : -1.f,x,y,dest.w,dest.h,px,z,roof)*exposure(px,py);
            }
        }
    }

    void finish(std::vector<Uint32>& pixels) {
        soften(work,1,tmp,box.w,box.h);
        soften(work,1,tmp,box.w,box.h);
        const int right=box.w-(box.x+box.w==width ? 0 : 2);
        const int bottom=box.h-(box.y+box.h==height ? 0 : 2);
        for (int y=2;y<bottom;++y) for (int x=2;x<right;++x)
            pixels[(box.y+y)*width+box.x+x]=work[y*box.w+x].rgba();
    }
};

struct Cel : Sprite {
    float pivotX=0,pivotY=0;

    void pose(SDL_Surface* sheet,SpriteSequence::Pose cell) {
        read(sheet,{cell.x,cell.y,cell.side,cell.side});
        pivotX=cell.side*.5f;
        pivotY=float(cell.baseline);
    }
};

struct Cycle {
    RosterSprites::Clip clip{};
    std::vector<Cel> frames;

    void read(SDL_Surface* sheet,RosterSprites::Clip source) {
        clip=source;
        frames.resize(clip.ends.size());
        for (int i=0;i<int(frames.size());++i) {
            auto& cel=frames[i];
            cel.read(sheet,{i%clip.columns*clip.width,clip.top+i/clip.columns*clip.height,clip.width,clip.height});
            cel.pivotX=float(clip.pivotX);
            cel.pivotY=float(clip.pivotY);
        }
    }

    const Cel& at(double seconds) const {
        return frames[clip.frame(float(std::fmod(seconds*1000,clip.duration())/clip.duration()))];
    }
};

// Relative foot positions from the Pixelart MCP visit scenes at 100 ms per key frame.
SDL_FPoint approach(size_t guest,float seconds) {
    struct Key { int frame; float x,y; };
    static constexpr Key walk[]{{0,162,-7},{6,134,-6},{12,107,-4},{18,79,-1},{24,52,0}};
    static constexpr Key bee[]{{0,178,-8},{4,151,-13},{9,121,-6},{13,98,1},{17,77,-6},{21,59,-4},{24,48,0}};
    static constexpr Key dragonfly[]{{0,178,-4},{5,146,0},{11,107,-9},{16,75,-13},{20,53,-7},{24,44,0}};
    const auto sample=[&](std::span<const Key> path) {
        const float frame=seconds*10;
        for (size_t i=1;i<path.size();++i) {
            const auto a=path[i-1], b=path[i];
            if (frame<=b.frame) {
                const float f=unit((frame-a.frame)/(b.frame-a.frame));
                return SDL_FPoint{std::lerp(a.x,b.x,f),std::lerp(a.y,b.y,f)};
            }
        }
        return SDL_FPoint{path.back().x,path.back().y};
    };
    return guest==5 ? sample(bee) : guest==6 ? sample(dragonfly) : sample(walk);
}
}

struct Sunrise::Animation {
    using Kind=FriendlyInteraction::Kind;
    static constexpr double travel=2.4, visit=2*travel+FriendlyInteraction::duration;
    Stage stage;
    Patch roof,path;
    std::array<Sprite,24> flags;
    std::array<Cycle,5> idle;
    std::array<Cycle,2> wings;
    Cel turn,walk[4][SpriteSequence::steps],friends[6][12];
    FriendlyGestures gestures;
    std::minstd_rand random;
    std::array<size_t,6> guests{1,2,3,4,5,6};
    size_t cursor=guests.size(),guest=0,gesture=0;
    Kind kind{};
    bool guestFirst=false;
    double start=0,arrival=0,lastTick=-1;
    int lastFlag=-1;
    const Cel* lastIdle=nullptr;

    Animation(Stage s,const std::vector<Pixel>& view,const std::vector<Light>& light,unsigned seed)
        : stage(s),
          roof({s.hall.x-5,s.hall.y-5,s.hall.w+10,s.hall.h*flagHeight/hallHeight+11},view,light),
          path({int(s.foot.x)-95,int(s.foot.y)-155,width,260},view,light),
          random(seed ? seed : unsigned(SDL_GetPerformanceCounter())) {
        auto sheet=load("assets/village_wind.png");
        for (int i=0;i<int(flags.size());++i)
            flags[i].read(sheet.get(),VillageLevelsArt::hallFlag(hallLevel,false,i));
        static constexpr auto hero=RosterSprites::levelSheet(RosterSprites::hero,1400);
        sheet=load("assets/roster_hero_1.png");
        for (size_t i=0;i<idle.size();++i) idle[i].read(sheet.get(),hero.clips[i]);
        turn.pose(load("assets/roster_flower_1.png").get(),SpriteSequence::flower(0,1));
        sheet=load("assets/roster_camp_1.png");
        for (int role=0;role<4;++role) for (int i=0;i<SpriteSequence::steps;++i)
            walk[role][i].pose(sheet.get(),SpriteSequence::camp(role,i+1,2));
        sheet=load("assets/roster_friends_1.png");
        for (int slot=0;slot<6;++slot) for (int i=0;i<12;++i) {
            auto& cel=friends[slot][i];
            cel.pose(sheet.get(),SpriteSequence::friendPose(i,slot));
            if (slot==5) cel.pivotX=cel.pivotY=32.5f;
        }
        static constexpr auto bee=RosterSprites::levelSheet(RosterSprites::bee,1000);
        static constexpr auto dragonfly=RosterSprites::levelSheet(RosterSprites::dragonfly,1000);
        wings[0].read(load("assets/roster_bee_1.png").get(),bee.clips[0]);
        wings[1].read(load("assets/roster_dragonfly_1.png").get(),dragonfly.clips[0]);
        schedule();
    }

    // Only advance the random stream between visits. Each ally gets one
    // turn before the next shuffle, with no repeats across the boundary.
    void schedule() {
        if (cursor==guests.size()) {
            std::shuffle(guests.begin(),guests.end(),random);
            if (guests.front()==guest) std::swap(guests[0],guests[1]);
            cursor=0;
        }
        guest=guests[cursor++];
        kind=guest>=5 ? Kind::Firefly : (random()%2 ? Kind::Apple : Kind::Greeting);
        guestFirst=guest<5 && random()%2;
        const double pause=std::uniform_real_distribution<double>(1, start==0 ? 2.5 : 6)(random);
        arrival=start+idle[gesture].clip.duration()*.001+pause;
    }

    void paint(const Cel& cel,SDL_FPoint point={},bool flip=false,float size=1,bool shadow=true) {
        if (!cel.w || size<=0) return;
        static constexpr auto hero=RosterSprites::levelSheet(RosterSprites::hero,1400);
        constexpr float zoom=focal/pathZ*2.05f/hero.clips[0].height;
        const float k=zoom*size;
        const int ax=int(std::round(stage.foot.x+point.x*zoom)), ay=int(std::round(stage.foot.y+point.y*zoom));
        const int pivot=int(std::round((flip ? cel.w-cel.pivotX : cel.pivotX)*k));
        const SDL_Rect dest{ax-pivot,ay-int(std::round(cel.pivotY*k)),
                            int(std::round(cel.w*k)),int(std::round(cel.h*k))};
        if (shadow && ay>horizon) {
            // Trace the current silhouette back towards the sun on the ground.
            const auto& box=path.box;
            for (int y=ay;y<box.y+box.h;++y) {
                const float distance=float(y-ay)/(ay-horizon);
                const float scale=k*(1+distance);
                const int sy=int(cel.pivotY-1-distance*focal*sunSlope/scale);
                const int left=dest.x+int(distance*(ax-sunX-pivot));
                const int right=left+int(cel.w*scale);
                for (int x=std::max(left,box.x);x<std::min(box.x+box.w,right);++x) {
                    const int sx=int((x-left)/scale),i=(y-box.y)*box.w+x-box.x;
                    if (cel.at(flip ? cel.w-1-sx : sx,sy).a && path.depth[i]>=pathZ/(1+distance)-.5f)
                        path.work[i]=path.base[i]*(.66f+.48f*distance);
                }
            }
        }
        path.stamp(cel,dest,flip);
    }

    void encounter(double t) {
        constexpr double departure=travel+FriendlyInteraction::duration;
        const bool leaving=t>=departure, talking=t>=travel && !leaving;
        const float approachTime=float(leaving ? visit-t : t);
        auto p=approach(guest,approachTime);
        if (talking) {
            const FriendlyInteraction::Pair pair{guestFirst ? guest : 0,guestFirst ? 0 : guest,kind,float(t-travel)};
            const SDL_FPoint hero{};
            gestures.animate(pair,guestFirst ? p : hero,guestFirst ? hero : p);
            paint(friends[0][gestures.figures[0].pose],{},true);
        } else if (approachTime<.3f) paint(idle[0].frames.front());
        else if (approachTime<.6f) paint(turn,{},true);
        else {
            const bool nod=!leaving && approachTime>=.8f && approachTime<1.f;
            paint(friends[0][nod ? FriendlyGestures::Dip : FriendlyGestures::Rest],{},true);
        }
        if (guest>=5) {
            const auto motion=talking ? gestures.figures[guest].flight : SDL_FPoint{};
            p.x+=motion.x;
            p.y+=motion.y-(guest==5 ? 30 : 33);
            paint(wings[guest-5].at(t),p,!leaving,1,false);
        } else if (talking) paint(friends[guest][gestures.figures[guest].pose],p);
        else {
            const int step=int((leaving ? t-departure : t)*10)%SpriteSequence::steps;
            paint(walk[guest-1][step],p,leaving);
        }
        if (talking) for (const auto& mark:gestures.marks)
            paint(friends[5][mark.prop],mark.point,false,mark.size,false);
    }

    bool draw(std::vector<Uint32>& pixels,double time,GameSettings::Quality quality) {
        const int fps=quality==GameSettings::High ? 24 : quality==GameSettings::Balanced ? 16 : 10;
        const double t=std::floor(time*fps)/fps;
        if (t==lastTick) return false;
        lastTick=t;
        const int flag=VillageLevelsArt::flagFrame(t);
        const bool windy=flag!=lastFlag;
        if (windy) {
            roof.reset();
            roof.stamp(flags[flag],stage.hall,false,true);
            roof.finish(pixels);
            lastFlag=flag;
        }
        while (t>=arrival+visit) {
            start=arrival+visit;
            gesture=(gesture+1)%idle.size();
            schedule();
        }
        const Cel* current=nullptr;
        if (t<arrival) {
            const double elapsed=t-start;
            const auto& cycle=idle[gesture];
            current=elapsed*1000<cycle.clip.duration() ? &cycle.at(elapsed) : &idle[0].frames.front();
            if (current==lastIdle) return windy;
        }
        lastIdle=current;
        path.reset();
        if (current) paint(*current);
        else encounter(t-arrival);
        path.finish(pixels);
        return true;
    }
};

Sunrise::~Sunrise()=default;

Sunrise::Sunrise(SDL_Renderer* renderer,unsigned seed) {
    texture.reset(SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,width,height));
    if (!texture) return;
    SDL_SetTextureScaleMode(texture.get(),SDL_SCALEMODE_LINEAR);
    Stage stage;
    auto view=panorama(stage);
    std::vector<Light> frame(view.size()), glow(view.size());
    const auto& riverArt=WaterSurface::pattern(WaterSurface::Style::River);
    for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
        const int i=y*width+x;
        const auto& p=view[i];
        auto c=p.light;
        if (p.water) {
            const float distance=unit((y-horizon)/335.f);
            const auto texel=riverArt[(y%WaterSurface::size)*WaterSurface::size+x%WaterSurface::size];
            const Light blue{float(texel>>24),float((texel>>16)&255),float((texel>>8)&255)};
            c=mix(c*Light{.96f,.83f,.88f},blue*Light{.72f,.73f,.64f},.11f+.68f*distance);
            c=mix(c,{147,126,150},unit(1.15f-distance*7));
            const float glint=unit((distance-.14f)*7)/(1+sq((x-sunX)/(19+distance*72)));
            river.push_back({x,y,glint});
        }
        // Accumulate light through openings in the treeline, fading the
        // shafts at the water's edge and on objects close to the camera.
        if (y>horizon-35 && !p.water && p.depth>12 && x<width/2) {
            float clear=0;
            for (int step=1;step<=20;++step) {
                const float f=step*.024f;
                const auto& q=view[int(y+(sunY-y)*f)*width+int(x+(sunX-x)*f)];
                clear+=unit((q.depth-23)/55);
            }
            c=c+sunlight*(clear*.0105f*unit((y-horizon+35)/83.f)*unit((p.depth-12)/12)/
                          (1+sq((x-sunX)/137)+sq((y-horizon)/143.f)));
        }
        frame[i]=c*exposure(x,y);
        glow[i]=c*unit((c.r+c.g-328)/240);
    }
    std::vector<Light> tmp(view.size());
    soften(glow,9,tmp);
    soften(glow,9,tmp);
    for (size_t i=0;i<view.size();++i) frame[i]=frame[i]+glow[i]*.23f;
    animation=std::make_unique<Animation>(stage,view,frame,seed);
    soften(frame,1,tmp);
    soften(frame,1,tmp);
    pixels.resize(view.size());
    reflection.resize(view.size());
    for (size_t i=0;i<view.size();++i) {
        pixels[i]=frame[i].rgba();
        if (view[i].water) reflection[i]=pixels[i];
    }
}

void Sunrise::render(SDL_Renderer* renderer,int w,int h,double time,GameSettings::Quality quality) {
    if (!texture || w<=0 || h<=0) return;
    const bool still=quality==GameSettings::Economy;
    // The two wave trains meet again every twelve seconds.
    const int tick=still ? 0 : int(std::fmod(time,12)*24);
    const int frame=quality==GameSettings::Balanced ? tick-tick%2 : tick;
    const bool animated=animation->draw(pixels,time,quality);
    if (frame!=lastFrame) {
        static const auto waves=[] {
            std::array<float,1024> table{};
            for (int i=0;i<1024;++i) table[i]=std::sin(i*std::numbers::pi_v<float>/512);
            return table;
        }();
        const int a=frame*1024/96,b=frame*1024/72;
        for (const auto& p:river) {
            const int i=p.y*width+p.x;
            const auto ripple=[&](int y) {
                const int phase=int(noise(0,y)*1024);
                return waves[(p.x*5+phase+a)&1023]+.52f*waves[(y*148+p.x*13-b)&1023];
            };
            const float wave=ripple(p.y);
            const auto shine=[](float v) { return unit((v-.71f)*1.8f); };
            const int row=std::clamp(p.y+int(wave*(p.y-horizon)*.029f),horizon,height-1);
            const auto mirror=reflection[row*width+p.x];
            const auto c=mirror ? mirror : reflection[i];
            const float glitter=p.glint*(.5f*shine(wave)+.25f*(shine(ripple(p.y-1))+shine(ripple(p.y+1))));
            const Light water{float(c>>24),float((c>>16)&255),float((c>>8)&255)};
            pixels[i]=(water+sunlight*(glitter*1.24f+.026f*wave)).rgba();
        }
    }
    if ((animated || frame!=lastFrame) && SDL_UpdateTexture(texture.get(),nullptr,pixels.data(),width*sizeof(Uint32)))
        lastFrame=frame;
    // When the sunrise and the path cannot fit together, use the eased
    // 32-second MCP camera move. Economy holds the shot on the visitors.
    const float seconds=still ? 0.f : float(std::fmod(time,32.0));
    const float phase=unit(std::max(16-seconds,seconds-21)/7);
    const float village=phase*phase*(3-2*phase);
    const float scale=std::max(float(w)/width,float(h)/height)*1.045f;
    const float narrow=unit((530-w/scale)/200);
    const float k=scale*(1+.19f*narrow*village);
    const float drift=still ? 0.f : float(std::sin(time*.096));
    const float visible=w/k;
    const float riverCentre=std::min({width*.5f,sunX+visible*unit((visible-185)/900),sunX+visible*.5f-45});
    const float roadCentre=std::clamp(870.f-visible*.5f,riverCentre,772.f);
    const float centre=std::lerp(riverCentre,roadCentre,village);
    const float skyTop=std::min((height-h/k)*.8f,sunY-31.f);
    const float top=std::lerp(skyTop,std::max(skyTop,485-h/k),village);
    const SDL_FRect bounds{w*.5f-k*centre+drift*16*k,-top*k,width*k,height*k};
    SDL_RenderTexture(renderer,texture.get(),nullptr,&bounds);
}
