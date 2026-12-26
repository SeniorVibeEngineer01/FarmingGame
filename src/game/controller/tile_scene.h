#pragma once
#include <set>
#include <string>
#include <string_view>
#include "scene.h"
#include "scene_manager.h"
#include "game/model/tile_model.h"
#include "game/model/fourth_beat.h"
#include "game/view/tile_renderer.h"
#include "game/model/iso_bases.h"
#include "game/model/trade_road.h"
#include "game/model/ally_attack.h"
#include "game/model/village_upgrades.h"
#include "game/model/village_builders.h"
#include "game/model/entities/player.h"
#include "game/view/strategy_atlas.h"
#include "game/view/village_panel.h"
#include "game/view/mine_rail.h"
#include "game/view/friendly_gestures.h"
#include "engine/view/camera.h"
#include "engine/input/mouse.h"
#include "engine/input/keyboard.h"
#include "engine/input/camera_pan.h"
#include "engine/input/virtual_joystick.h"
#include "engine/ui/ui_manager.h"

// The joystick should only show on mobile platforms so we define this macro
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
#define GAME_MOBILE 1
#else
#define GAME_MOBILE 0
#endif

class StoryMemory;

class TileScene : public Scene {
public:
    TileScene(SDL_Renderer* renderer, SceneManager& sceneManager, const Selection &selection,
              StrategySprites::Atlas::Preparation* prepared=nullptr);
    ~TileScene() override;
    bool handlesEscape() const override { return reading || overview || fallFrame>0 || finished() || panel.active() || builderSelected(); }

    bool combatMusic() const override;
    void showOverview();
    void handleEvent(SDL_Event& event) override;
    void update(double dt) override;
    void render(double fps) override;
    bool prepareCapture(std::string_view scene, int fps);
    SDL_FPoint captureFrame(int frame, int totalFrames, int fps);
    bool captureComplete() const;

private:
    friend class Tutorial;
    friend class RegionLoad;
    void fitOverview(int w,int h);
    void updateVillage(double dt);
    void populateVillage();
    float renderVillage(int winW, int winH, size_t* warmIndex=nullptr);
    SDL_Renderer* renderer;
    SceneManager& sceneManager;
    std::unique_ptr<Player> player;

    TileModel tileModel;
    DayCycle dayCycle;
    TileRenderer tileRenderer;
    IsoBases bases;
    SkeletonEncounter skeleton;
    StrategySprites::Atlas campArt;
    VillageSupplies supplies;
    VillagePanel panel;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> actionIcons{
        FigureAnimations::load(renderer,"assets/village_actions.png"),SDL_DestroyTexture};
    std::array<SDL_FPoint,3> houses{}, barracks{}, depots{};
    std::vector<MineRail> rails;
    MineRail::CartSheets mineCart{"assets/mine_cart.png"};
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> switchArt{
        FigureAnimations::load(renderer,"assets/mine_switch.png"),SDL_DestroyTexture};
    std::array<TradeRoad,3> roads;
    FigureAnimations::LevelSheets traders{"assets/village_trade.png"};
    double tradeClock=0;
    void startTrade();
    std::filesystem::path villageSave;
    std::size_t initialBuildings=0;
    bool spaciousVillage=true;
    std::vector<std::size_t> rivalSites; // Global building indices skipped by the home upgrade menu.
    static constexpr int rivalLimit=2; // per village and building kind, including destroyed sites
    static constexpr int searchRadius=10;
    static constexpr float constructionInterval=50;
    struct RivalPlan {
        float delay;
        std::size_t probe=0;
        bool alternate=false;
    };
    std::array<RivalPlan,2> rivalPlans{{{32},{42}}};
    void updateRivalConstruction(float elapsed);
    bool expandVillage(int base, StrategyCampaign::Kind kind, RivalPlan& plan);
    bool readLayout(std::istream& in, std::string& version, std::vector<IsoBases::Placement>& sites);
    bool restoreVillage(std::istream& in, const std::string& version, std::span<const IsoBases::Placement> sites);
    bool pendingCheckpoint=false;
    bool saveVillage();
    Selection region;
    // The chronicle belongs to this village, including while its hints are hidden.
    std::optional<FourthBeat> tale, legacyTale;
    std::unique_ptr<StoryMemory> memory;
    decltype(actionIcons) book{nullptr,SDL_DestroyTexture}, storyFrame{nullptr,SDL_DestroyTexture};
    bool reading=false, storySaveFailed=false;
    int response=0;
    struct Objective {
        FourthBeat::Place place;
        SDL_FPoint foot;
        int station;
        bool ready;
        bool enemy() const { return place==FourthBeat::Marshal || place==FourthBeat::Golem; }
    };
    void loadStoryArt();
    Objective objective() const;
    void followStory(int w,int h);
    void respond(int answer);
    bool storyClick(SDL_FPoint point,int w,int h);
    bool storyEvent(const SDL_Event& event,int w,int h);
    void drawStory(int w,int h);
    bool overview=false, backupFailed=false;
    Camera villageCamera;
    double saveClock=0, endingTime=0, fallFrame=0;
    double approachFall(double dt);
    void updateFall(double dt);
    void renderFall(int w,int h);
    decltype(actionIcons) hallImpact{nullptr,SDL_DestroyTexture};
    static constexpr int framesPerShot=40, storyFrames=5*framesPerShot;
    static constexpr double frameSeconds=.08, storyDuration=storyFrames*frameSeconds;
    bool finished() const { return skeleton.ending()!=SkeletonEncounter::Ending::None; }
    void returnToWorld();
    void leaveOverview();
    void handleOverview(SDL_Event& event,int w,int h);
    void renderOverview(int w,int h,double fps);
    void drawOverviewPins(int w,int h);
    void renderWarning(int w,int h);
    void handleEnding(SDL_Event& event,int w,int h);
    void renderEnding(int w,int h);
    void restartRegion();
    UIManager mapUI{renderer}, endingUI{renderer};
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> pins{
        FigureAnimations::load(renderer,"assets/tactical_pins.png"),SDL_DestroyTexture};
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> story{nullptr,SDL_DestroyTexture};
    decltype(story) nextStoryPage{nullptr,SDL_DestroyTexture};
    int storyPage=-1;
    void drawTradePaths();
    void drawTrade(int index, bool stall);
    void followTrader(int index);

    struct UnitOrder {
        std::optional<SDL_FPoint> destination;
        std::optional<std::size_t> enemy;
        SDL_FPoint approachOffset{};
        StrategySprites::UnitMotion motion;
        float walkPhase = 0;
        AllyAttack attack;
    };

    struct Proposal {
        IsoBases::Placement site;
        MineRoute route;
        std::string problem;
        std::optional<TileModel::Tree> blocker;
    };
    std::optional<Proposal> proposal;
    SDL_FPoint heroSpawn{};
    bool survey(SDL_FPoint screen);
    std::string planSite(Proposal& plan, const IsoBases& village, std::span<const MineRoute* const> tracks);
    void checkGround(Proposal& plan, std::span<const MineRoute* const> tracks);
    std::string occupancy(const IsoBases::Placement& site) const;
    bool construct(Proposal& plan);
    std::string buildNotice() const;
    void buildAtSurvey();
    void drawSurvey(const std::string& notice);
    void registerBuilding(const IsoBases::Placement& building);

    std::vector<VillageBuilder> builders;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> builderArt{
        FigureAnimations::load(renderer,"assets/village_builders.png"),SDL_DestroyTexture};
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> axeArt{
        FigureAnimations::load(renderer,"assets/village_axes.png"),SDL_DestroyTexture};
    std::string repairNotice;
    float noticeTime=0;
    std::size_t firstBuilder() const { return defenders.size()+1; }
    bool builderSelected() const { return !selected.empty() && *selected.rbegin()>=firstBuilder(); }
    std::optional<std::size_t> builderAt(SDL_FPoint screen);
    bool handleRepairClick(SDL_FPoint screen);
    bool handleTreeClick(SDL_FPoint projected);
    void markTree(const TileModel::Tree& tree);
    void drawBuilderTools(int w,int h);
    void updateBuilders(float elapsed);
    void drawBuilder(std::size_t index);
    SDL_FPoint workerFoot(SDL_FPoint position);
    void showRepairNotice(const std::string& message);
    enum class Click { Mouse, Touch, Order };
    void handleWorldClick(SDL_FPoint screen, Click click, bool additive = false);
    bool handleVillageClick(SDL_FPoint screen, bool touch);
    void focusVillage(int base);
    void toggleVillageMenu(GameSettings::Shortcut action, int w, int h);
    struct BuildingHover {
        int slot;
        VillagePanel::BuildingActions actions;
    };
    std::optional<BuildingHover> hovered;
    std::optional<BuildingHover> buildingAt(SDL_FPoint screen, int w, int h, bool keepHover=false);
    bool openBuildingAt(SDL_FPoint screen, bool touch);
    void drawBuildingHover(int w, int h);
    void selectGroup(SDL_FRect area, bool additive);
    void orderGroup(std::optional<std::size_t> enemy, SDL_FPoint point);
    void updateAllies(float elapsed);
    FriendlyInteraction interaction;
    FriendlyGestures gestures;
    FigureAnimations::LevelSheets friendArt{"assets/roster_friends.png"};
    void updateInteractions(float elapsed);
    SDL_FPoint allyVisualFoot(std::size_t index);
    SDL_FPoint projectFoot(SDL_FPoint foot);
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> commandArt{
        FigureAnimations::load(renderer,"assets/command.png"),SDL_DestroyTexture};
    struct UnitMarker { SDL_FPoint head; SDL_FRect eye{}; };
    UnitMarker markerFor(std::size_t slot);
    UnitMarker markerAt(SDL_FPoint p,SDL_FPoint foot,SDL_FRect box);
    std::optional<std::size_t> obscuredUnitAt(SDL_FPoint screen);
    void drawSelection(SDL_FPoint foot);
    void drawUnitMarkers();

    std::optional<SDL_FPoint> heroDestination;
    std::vector<UnitOrder> allyOrders;
    std::vector<SkeletonEncounter::Defender> defenders;
    VillageUpgrades upgrades{supplies,skeleton,defenders};
    int buildingSlot(const IsoBases::Placement& site) const;
    SDL_FPoint upgradeFoot(VillageUpgrades::Target target);
    void chooseUpgrade(VillageUpgrades::Target target, int w, int h);
    void handleUpgradeClick(SDL_FPoint screen, int w, int h);
    void drawUpgradeMarker();
    // Hero, fixed defender posts, then the builders from each hut in construction order.
    std::set<std::size_t> selected{0};
    std::optional<SDL_FPoint> dragStart, panStart;
    SDL_FPoint pointer{-1,-1};
    bool draggingSelection = false;
    bool freeCam = false;

    std::string_view captureScene;
    SDL_FPoint captureDirection{};
    SDL_FPoint captureCenter{};
    SDL_FPoint captureTarget{};
    SDL_FPoint captureInput{};
    bool captureActionSeen = false;
    bool captureActionFinished = false;

    Camera camera;
    SDL_Event dummyEvent;
    Mouse mouse;
    Keyboard keyboard;
    CameraPan cameraPan;
    UIManager ui;
    VirtualJoystick joystick;
};
