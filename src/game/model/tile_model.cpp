#include "tile_model.h"
#include <random>
#include <istream>
#include <ostream>

TileModel::TileModel(const Selection& selection, Biome (*terrainOverride)(int, int))
    : terrainOverride(terrainOverride) {
    this->selection = selection;
    perlinNoise = siv::PerlinNoise{std::mt19937_64{terrainSeed()}};
}

std::uint64_t TileModel::terrainSeed() const {
    // Retain the original terrain and save headers for the pre-seed map.
    if (selection.worldSeed==storySeed) return selection.regionId();
    // Only the seed and snapped cell choose the noise field. A change to
    // the map palette must not move mountains or forests to different tiles.
    const std::uint64_t cell=selection.regionId()&0xffffffffULL;
    return cell ^ (selection.worldSeed*0x9e3779b97f4a7c15ULL);
}

namespace {
// Visit only the diamond cells whose slightly offset trunks can touch this rectangle.
template<class Visit>
void nearTrunks(TileModel& terrain, SDL_FPoint center, float rx, float ry, Visit visit) {
    const auto p=TileModel::worldToTile(center.x,center.y);
    const float range=(rx+6)/TILE_WIDTH+(ry+3)/TILE_HEIGHT;
    for (int y=std::max(0,int(std::ceil(p.y-range)));y<=std::min(TILE_SIZE-1,int(p.y+range));++y)
        for (int x=std::max(0,int(std::ceil(p.x-range)));x<=std::min(TILE_SIZE-1,int(p.x+range));++x) {
            const auto t=terrain.tree(y*TILE_SIZE+x);
            if (t && std::abs(t->foot.x-center.x)<=rx && std::abs(t->foot.y-center.y)<=ry && visit(*t)) return;
        }
}
}

std::optional<TileModel::Tree> TileModel::tree(int id) {
    if (id<0 || id>=TILE_SIZE*TILE_SIZE) return {};
    const int x=id%TILE_SIZE, y=id/TILE_SIZE;
    const auto biome=getBiome(x,y);
    if (biome!=Biome::GRASS && biome!=Biome::FOREST && biome!=Biome::SNOW) return {};
    const auto seed=terrainSeed();
    auto hash=std::uint32_t(id)^std::uint32_t(seed)^std::uint32_t(seed>>32);
    hash=(hash^(hash>>16))*0x7feb352du;
    hash=(hash^(hash>>15))*0x846ca68bu;
    hash^=hash>>16;
    // Continuous patches cross chunk boundaries. A separate roll leaves gaps inside a stand.
    const double grove=perlinNoise.noise2D(x*.108+19.7,y*.108-31.3);
    const double cover=biome==Biome::FOREST ? .56 : biome==Biome::SNOW ? .29 : .08;
    if ((hash&1023)/1024.0>=std::clamp(cover+grove*1.25,.025,.84) ||
        clearings.contains(id) || felled(id)) return {};
    auto foot=tileToWorld(x,y);
    foot.x+=int((hash>>10)%13)-6;
    foot.y+=int((hash>>15)%7)-3;
    for (const auto& village:villages) {
        const auto hall=tileToWorld(village.x-2,village.y-2);
        // Keep a first hut possible even when the village starts inside a forest.
        const float dx=(foot.x-hall.x)/448, dy=(foot.y-hall.y-80)/256;
        if (dx*dx+dy*dy<1) return {};
        if (village.spacious) {
            // Two flanks and a southern meadow leave wooded gaps between
            // building areas. Follow the local grove noise at their edges.
            const float side=(std::abs(foot.x-hall.x)-272)/216, back=(foot.y-hall.y+80)/275;
            const float front=(foot.y-hall.y-244)/208, across=(foot.x-hall.x)/330;
            if (std::min(side*side+back*back,front*front+across*across)<1+grove*.35) return {};
        }
    }
    if (stairsAt(x,y) || (stairsAt(x-1,y)&1) || (stairsAt(x,y-1)&2)) return {};
    const float h=getElevationAtVertex(x,y);
    for (int j=0;j<2;++j) for (int i=0;i<2;++i) {
        const auto v=terrainAtVertex(x+i,y+j);
        if (v.trail>.29f || v.height<=0 || std::abs(v.height-h)>3.f) return {};
    }
    return Tree{id,int((hash>>20)%6)+(biome==Biome::SNOW?6:0),foot};
}

std::optional<TileModel::Tree> TileModel::treeIn(SDL_FPoint center,float halfWidth,float halfHeight) {
    std::optional<Tree> hit;
    nearTrunks(*this,center,halfWidth,halfHeight,[&](const Tree& t) {
        hit=t;
        return true;
    });
    return hit;
}

void TileModel::reserveTrees(SDL_FPoint center,float halfWidth,float halfHeight) {
    nearTrunks(*this,center,halfWidth,halfHeight,[&](const Tree& t) {
        clearings.insert(t.id);
        return false;
    });
}

bool TileModel::felled(int id) const {
    const auto it=cuts.find(id);
    return it!=cuts.end() && it->second>=treeHits;
}

bool TileModel::chop(int id) {
    return tree(id) && ++cuts[id]==treeHits;
}

void TileModel::writeTrees(std::ostream& out) const {
    if (cuts.empty()) return;
    out<<"WOODLAND1 "<<cuts.size()<<'\n';
    for (const auto& [id,hits]:cuts) out<<id<<' '<<hits<<'\n';
}

bool TileModel::readTrees(std::istream& in) {
    // Older villages end immediately after the workers or battle.
    if (in.eof() || (in>>std::ws).eof()) {
        cuts.clear();
        return !in.bad();
    }
    std::string tag;
    int count;
    if (!(in>>tag>>count) || tag!="WOODLAND1" || count<0 || count>TILE_SIZE*TILE_SIZE) return false;
    decltype(cuts) saved;
    for (int i=0;i<count;++i) {
        int id,hits;
        if (!(in>>id>>hits) || id<0 || id>=TILE_SIZE*TILE_SIZE || hits<1 || hits>treeHits ||
            !saved.emplace(id,hits).second) return false;
    }
    cuts=std::move(saved);
    return true;
}

bool TileModel::crossesStructure(SDL_FPoint from, SDL_FPoint to) const {
    // A long ray sampled at regular intervals can miss the corner that
    // blocks the very next movement step. Test the entire open footprint.
    for (const auto& base : structures) {
        const float dx=base.halfWidth-.01f, dy=structureHalfHeight-.01f;
        const SDL_FRect bounds{base.foot.x-dx,base.foot.y-dy,2*dx,2*dy};
        auto a=from,b=to;
        if (SDL_GetRectAndLineIntersectionFloat(&bounds,&a.x,&a.y,&b.x,&b.y)) return true;
    }
    return false;
}

SDL_FPoint TileModel::groundAtProjection(SDL_FPoint point) {
    // A terrace rises less than half a tile, so projected depth stays monotonic.
    // Invert the same triangle surface used for movement and rendering.
    float low = 0, high = maxElevation;
    for (int i = 0; i < 16; ++i) {
        const float offset = (low + high) * 0.5f;
        const float height = getElevationAtWorld(point.x, point.y + offset);
        if (height == offset) break;
        if (height > offset) low = offset;
        else high = offset;
    }
    point.y += getElevationAtWorld(point.x, point.y + (low + high) * 0.5f);
    return point;
}

// A tile belongs to exactly one plateau. Vertex shading, clicks and movement
// all use the same boundaries, including at the seam of two generated chunks.
int TileModel::terrace(int x,int y) {
    x=std::clamp(x,0,TILE_SIZE-1);
    y=std::clamp(y,0,TILE_SIZE-1);
    const int cx=x/TILE_CHUNK_SIZE, cy=y/TILE_CHUNK_SIZE;
    auto& chunk=getChunk(cx,cy);
    if (!chunk.levelsReady) generateTerraces(chunk,cx,cy);
    return chunk.levels[(y%TILE_CHUNK_SIZE)*TILE_CHUNK_SIZE+x%TILE_CHUNK_SIZE];
}

void TileModel::levelVillages(const std::array<SDL_FPoint,3>& halls, bool spacious) {
    // The village sites are known after the dry-ground search and before
    // the first frame. Keep foundations and the paths between them level.
    std::vector<VillageSite> sites;
    for (auto hall:halls) {
        const auto p=worldToTile(hall.x,hall.y);
        const int x=int(p.x)+2, y=int(p.y)+2;
        sites.push_back({x,y,terrace(x,y),spacious && sites.empty()});
    }
    villages=std::move(sites);
    elevationSlots.fill(0);
    elevationCache.clear();
    for (auto& chunk:chunkCache) {
        chunk.levelsReady=false;
        chunk.stairs.fill(0);
        chunk.stairBlocks.fill(false);
    }
}

void TileModel::generateTerraces(Chunk& chunk,int cx,int cy) {
    // Close hollows with a wider footprint than the one used to trim peaks.
    // Two rounded radius-two passes in either direction remove small bowls
    // even at chunk seams. The last two passes trim thin spurs at the shore.
    constexpr int passes=6, pad=2*passes, width=TILE_CHUNK_SIZE+2*pad;
    std::array<Uint8,width*width> a{}, b{};
    for (int j=0;j<width;++j) for (int i=0;i<width;++i) {
        const int x=std::clamp(cx*TILE_CHUNK_SIZE+i-pad,0,TILE_SIZE-1);
        const int y=std::clamp(cy*TILE_CHUNK_SIZE+j-pad,0,TILE_SIZE-1);
        const double field=perlinNoise.normalizedOctave2D_01(x*.024+137.2,y*.024-83.4,2,.22);
        int level=std::clamp(int((field-.20)/.12),0,4);
        for (const auto& site:villages) {
            const int dx=std::abs(site.x-x), dy=std::abs(site.y-y);
            const int radius=std::max(dx,dy)+std::min(dx,dy)/2;
            const int core=site.spacious ? 11 : 4;
            const int relief=std::max(0,(radius-core)/2);
            level=std::clamp(level,site.level-relief,site.level+relief);
        }
        a[j*width+i]=Uint8(level);
    }
    for (int pass=0;pass<passes;++pass) {
        const int margin=2*(pass+1);
        const bool expand=pass<2 || pass==5;
        for (int j=margin;j<width-margin;++j) for (int i=margin;i<width-margin;++i) {
            Uint8 value=a[j*width+i];
            for (int dy=-2;dy<=2;++dy) {
                const int radius=std::abs(dy)==2 ? 1 : 2;
                for (int dx=-radius;dx<=radius;++dx) {
                    const auto h=a[(j+dy)*width+i+dx];
                    value=expand ? std::max(value,h) : std::min(value,h);
                }
            }
            // Cut the river valley after closing hollows. A narrow stream
            // must keep its beach and must never be filled in as a pit.
            if (pass==3) {
                const int x=std::clamp(cx*TILE_CHUNK_SIZE+i-pad,0,TILE_SIZE-1);
                const int y=std::clamp(cy*TILE_CHUNK_SIZE+j-pad,0,TILE_SIZE-1);
                const int shore=shoreDistanceSquared(x,y);
                const Uint8 cap=shore<9 ? 0 : shore<25 ? 1 : shore<49 ? 2 : shore<64 ? 3 : 4;
                value=std::min(value,cap);
            }
            b[j*width+i]=value;
        }
        a.swap(b);
    }
    for (int row=0;row<TILE_CHUNK_SIZE;++row)
        std::copy_n(a.begin()+(row+pad)*width+pad,TILE_CHUNK_SIZE,chunk.levels.begin()+row*TILE_CHUNK_SIZE);
    chunk.levelsReady=true;
}

TileModel::TerrainVertex TileModel::generateVertex(int x, int y) {
    const int shore=shoreDistanceSquared(x,y);
    if (!shore) return {0,0};
    // The four shared corners soften turns without leaving partial cliff
    // rings. Dirt paths change colour only; they cannot cut a hole in a ledge.
    const int sum=terrace(x-1,y-1)+terrace(x,y-1)+terrace(x-1,y)+terrace(x,y);
    // Only the beach slopes down to the water. Capping the full height here
    // would move the visible rock band away from its actual crossing.
    const float h=std::min(lowland,1.1f*shore)+sum*terraceRise*.25f;
    return {h,trailAtVertex(x,y),sum ? 1.f : 0.f};
}

// A block owns only edges pointing east or south. Its outer row and column
// participate in the connectivity search so crossing a block seam works too.
void TileModel::generateStairs(Chunk& chunk,int x0,int y0) {
    constexpr int side=stairBlock+1;
    struct Link { int from,delta,score; };
    std::vector<Link> links;
    std::array<int,side*side> group{}, level{};
    const auto root=[&](int i) {
        while (i!=group[i]) { group[i]=group[group[i]]; i=group[i]; }
        return i;
    };
    for (int i=0;i<side*side;++i) {
        const int x=x0+i%side, y=y0+i/side;
        const auto biome=getBiome(x,y);
        group[i]=i;
        level[i]=biome==Biome::ROCK || isWaterBiome(biome) ? -1 : terrace(x,y);
    }
    for (int i=0;i<side*side;++i) {
        if (level[i]<0) continue;
        const int x=x0+i%side, y=y0+i/side;
        for (int d : {1,side}) {
            if ((d==1 && i%side==stairBlock) || i+d>=side*side || level[i+d]<0) continue;
            if (level[i]==level[i+d]) {
                group[root(i+d)]=root(i);
                continue;
            }
            if (i%side==stairBlock || i/side==stairBlock) continue;
            const int dx=d==1, dy=d==side;
            // Prefer a straight stretch with clear landings and an existing path.
            int score=int(trailAtVertex(x+dx,y+dy)*32);
            for (int k : {-1,1})
                if (terrace(x+k*dy,y+k*dx)==level[i] &&
                    terrace(x+dx+k*dy,y+dy+k*dx)==level[i+d]) score+=64;
            if (terrace(x-dx,y-dy)==level[i] && terrace(x+2*dx,y+2*dy)==level[i+d]) score+=32;
            score+=int((Uint32(x)*73856093u ^ Uint32(y)*19349663u ^ Uint32(terrainSeed()))%31);
            links.push_back({i,d,score});
        }
    }
    // A spanning forest connects even small peninsulas without opening
    // every cliff face. The order and tie break are deterministic.
    std::stable_sort(links.begin(),links.end(),[](Link a,Link b){return a.score>b.score;});
    for (const auto& link:links) {
        const int i=link.from, a=root(i), b=root(i+link.delta);
        if (a==b) continue;
        group[a]=b;
        const int x=(x0+i%side)%TILE_CHUNK_SIZE, y=(y0+i/side)%TILE_CHUNK_SIZE;
        chunk.stairs[y*TILE_CHUNK_SIZE+x]|=link.delta==1 ? 1 : 2;
    }
}

Uint8 TileModel::stairsAt(int x,int y) {
    if (x<0 || y<0 || x>=TILE_SIZE || y>=TILE_SIZE) return 0;
    auto& chunk=getChunk(x/TILE_CHUNK_SIZE,y/TILE_CHUNK_SIZE);
    const int bx=(x%TILE_CHUNK_SIZE)/stairBlock, by=(y%TILE_CHUNK_SIZE)/stairBlock;
    auto& ready=chunk.stairBlocks[by*(TILE_CHUNK_SIZE/stairBlock)+bx];
    if (!ready) {
        generateStairs(chunk,x-x%stairBlock,y-y%stairBlock);
        ready=true;
    }
    return chunk.stairs[(y%TILE_CHUNK_SIZE)*TILE_CHUNK_SIZE+x%TILE_CHUNK_SIZE];
}

bool TileModel::coversStairs(SDL_FPoint foot,float halfWidth) {
    const auto tile=worldToTile(foot.x,foot.y);
    // Keep both landings free, including the first step behind a roof.
    for (int y=int(tile.y)-4;y<=int(tile.y)+4;++y) for (int x=int(tile.x)-4;x<=int(tile.x)+4;++x) {
        const auto mask=stairsAt(x,y);
        for (int bit : {1,2}) {
            if (!(mask&bit)) continue;
            const auto stair=tileToWorld(x+(bit==1?.5f:0),y+(bit==2?.5f:0));
            if (std::abs(stair.x-foot.x)<halfWidth+24 && stair.y>foot.y-54 && stair.y<foot.y+28)
                return true;
        }
    }
    return false;
}

namespace {
// Visit every crossed tile edge. Sampling at fixed intervals skips corners
// of diamonds, especially when following a long route toward a staircase.
template<class Pass>
bool traceTiles(SDL_FPoint from,SDL_FPoint to,Pass pass) {
    const auto a=TileModel::worldToTile(from.x,from.y), b=TileModel::worldToTile(to.x,to.y);
    const auto cell=[](float v){return int(std::floor(v+.5f));};
    int x=cell(a.x),y=cell(a.y);
    const int endX=cell(b.x),endY=cell(b.y);
    const int sx=endX>x ? 1 : -1, sy=endY>y ? 1 : -1;
    while (x!=endX || y!=endY) {
        const float tx=x==endX ? 2.f : (x+sx*.5f-a.x)/(b.x-a.x);
        const float ty=y==endY ? 2.f : (y+sy*.5f-a.y)/(b.y-a.y);
        if (tx<=ty && !pass(x,y,x+sx,y,std::lerp(a.y,b.y,tx)-y)) return false;
        if (ty<=tx && !pass(x,y,x,y+sy,std::lerp(a.x,b.x,ty)-x)) return false;
        if (tx==ty && !pass(x,y,x+sx,y+sy,.5f)) return false;
        if (tx<=ty) x+=sx;
        if (ty<=tx) y+=sy;
    }
    return true;
}
}

bool TileModel::crossesLedge(SDL_FPoint from,SDL_FPoint to) {
    return !traceTiles(from,to,[&](int x,int y,int u,int v,float offset) {
        if (terrace(x,y)==terrace(u,v)) return true;
        // Only the middle of the edge is inside the two stone cheeks.
        return std::abs(offset)<=.4f && (stairsAt(std::min(x,u),std::min(y,v)) & (x==u ? 2 : 1));
    });
}

bool TileModel::clearRay(SDL_FPoint from,SDL_FPoint to,bool allowWater) {
    if (crossesStructure(from,to)) return false;
    for (const auto offset:footSamples) {
        const SDL_FPoint a{from.x+offset.x,from.y+offset.y}, b{to.x+offset.x,to.y+offset.y};
        const bool dry=!allowWater && offset.x==0 && offset.y==0;
        const auto open=[&](Biome biome){return biome!=Biome::ROCK && !(dry && isWaterBiome(biome));};
        if (!open(getBiomeAtWorld(b.x,b.y)) ||
            !traceTiles(a,b,[&](int,int,int u,int v,float){return open(getBiome(u,v));})) return false;
    }
    return true;
}

int TileModel::shoreDistanceSquared(int x, int y) {
    const int left = std::max(x - shoreRadius, 0), right = std::min(x + shoreRadius, TILE_SIZE);
    const int top = std::max(y - shoreRadius, 0), bottom = std::min(y + shoreRadius, TILE_SIZE);
    const int cx = left / TILE_CHUNK_SIZE, offset = left % TILE_CHUNK_SIZE;
    const bool spansChunks = right - left > TILE_CHUNK_SIZE - offset;
    const auto mask = (1u << (right - left)) - 1u;
    const auto pack = [&](std::uint32_t west, std::uint32_t east) {
        auto bits = west >> offset;
        if (spansChunks) bits |= east << (TILE_CHUNK_SIZE - offset);
        return (bits & mask) << (left - (x - shoreRadius));
    };

    // Resolve chunk references once and skip dry columns before scanning rows.
    int distance = shoreRadius * shoreRadius;
    for (int cy = top / TILE_CHUNK_SIZE; cy <= (bottom - 1) / TILE_CHUNK_SIZE; ++cy) {
        const auto& west = getChunk(cx, cy);
        const auto* east = spansChunks ? &getChunk(cx + 1, cy) : nullptr;
        if (!pack(west.waterColumns, east ? east->waterColumns : 0)) continue;
        const int origin = cy * TILE_CHUNK_SIZE;
        for (int iy = std::max(top, origin); iy < std::min(bottom, origin + TILE_CHUNK_SIZE); ++iy) {
            const int gapY = std::max({y - iy - 1, iy - y, 0});
            if (gapY * gapY >= distance) continue;
            const int row = iy - origin;
            const auto bits = pack(west.waterRows[row], east ? east->waterRows[row] : 0);
            if (!bits) continue;
            const int gapX = std::min(shoreRadius - static_cast<int>(std::bit_width(bits & ((1u << shoreRadius) - 1u))),
                                      std::countr_zero(bits >> shoreRadius));
            distance = std::min(distance, gapX * gapX + gapY * gapY);
            if (distance == 0) return 0;
        }
    }
    return distance;
}

TileModel::Chunk TileModel::generateChunk(int cx, int cy) {
    Chunk chunk;
    const auto color = selection.selectionColor;
    const bool coldWorld = (color.r == SNOW.r && color.g == SNOW.g && color.b == SNOW.b)
                        || (color.r == ROCK.r && color.g == ROCK.g && color.b == ROCK.b);

    for (int ly = 0; ly < TILE_CHUNK_SIZE; ly++) {
        for (int lx = 0; lx < TILE_CHUNK_SIZE; lx++) {
            const int x = cx * TILE_CHUNK_SIZE + lx;
            const int y = cy * TILE_CHUNK_SIZE + ly;

            if (terrainOverride) {
                const auto biome = terrainOverride(x, y);
                chunk.biomes[ly * TILE_CHUNK_SIZE + lx] = biome;
                if (isWaterBiome(biome)) chunk.waterRows[ly] |= 1u << lx;
                continue;
            }

            // Base terrain height
            const double height = perlinNoise.normalizedOctave2D_01(x * 0.004, y * 0.004, 4, 0.5);

            Biome b;

            // Reject biomes that don't need Rivers or Moisture
            if (height < 0.20) {
                b = Biome::DEEP_WATER;
            } else if (height < 0.25) {
                b = Biome::SHALLOW_WATER;
            } else if (height >= 0.85) {
                b = Biome::SNOW;
            } else { // Now we are guaranteed to be on land
                // River Generation
                const double rNoise = riverNoiseAtTile(x, y);
                const double riverDist = std::abs(rNoise - 0.5) * 2.0;

                if (riverDist < 0.04) {
                    b = Biome::SHALLOW_WATER;
                    chunk.riverRows[ly] |= 1u << lx;
                } else if (height < 0.28) {
                    b = Biome::SAND;
                } else if (height < 0.65) {
                    // Moisture
                    const double moisture = perlinNoise.normalizedOctave2D_01(x * 0.008 + 100, y * 0.008 + 100, 2, 0.5);
                    b = (moisture > 0.55) ? Biome::FOREST : Biome::GRASS;
                } else if (height < 0.75) {
                    b = Biome::DIRT;
                } else { // height >= 0.75 && height < 0.85
                    b = Biome::ROCK;
                }
            }
            if (coldWorld && (b == Biome::GRASS || b == Biome::FOREST || b == Biome::DIRT))
                b = Biome::SNOW;
            chunk.biomes[ly * TILE_CHUNK_SIZE + lx] = b;
            if (isWaterBiome(b)) chunk.waterRows[ly] |= 1u << lx;
        }
        chunk.waterColumns |= chunk.waterRows[ly];
    }
    return chunk;
}
