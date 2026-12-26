#pragma once
#include <filesystem>
#include <memory>
#include "scene.h"
#include "game/model/exploration.h"
#include "game/model/game_settings.h"

class SceneManager {
public:
    // Only the interactive application opts into persistent villages.
    std::filesystem::path villageDirectory;
    // New solo worlds each have their own directory. The original map still
    // carries the story chapters. LAN and demos opt out.
    enum Chronicle { Disabled, Hidden, Following };
    Chronicle chronicle=Disabled;

    std::filesystem::path villagePath(std::uint64_t id) const {
        const auto name="village-"+std::to_string(id)+".sav";
        const auto current=villageDirectory/name;
        if (chronicle!=Disabled && !villageDirectory.empty()) {
            // Recover older free-world villages in place. Never replace a
            // singleplayer village if both profiles used the same field.
            std::error_code ec;
            if (!std::filesystem::exists(current,ec) && !ec) {
                const auto old=villageDirectory/"story"/name;
                if (std::filesystem::is_regular_file(old,ec)) return old;
            }
        }
        return current;
    }

    GameSettings settings;
    unsigned guestPan=0; // Physical keys stay local. The second player sends four direction flags.
    unsigned worldSeed=storySeed;
    std::string worldName;
    bool menuEnabled=false, menuRequested=false;

    void setScene(std::unique_ptr<Scene> newScene) {
        previousScene.reset();
        returnPending = false;
        activeScene = std::move(newScene);
    }

    void enterScene(std::unique_ptr<Scene> newScene) {
        previousScene = std::move(activeScene);
        activeScene = std::move(newScene);
    }

    void replaceAfterEvent(std::unique_ptr<Scene> scene) {
        replacement=std::move(scene);
    }

    bool returnToPreviousAfterEvent() {
        returnPending = previousScene != nullptr;
        return returnPending;
    }

    bool combatMusic() const { return activeScene && activeScene->combatMusic(); }
    bool loading() const { return activeScene && activeScene->loading(); }
    bool handlesEscape() const { return activeScene && activeScene->handlesEscape(); }

    void handleEvent(SDL_Event& event) {
        if (activeScene) activeScene->handleEvent(event);
        // The button callback must finish before its owning scene is destroyed.
        if (replacement) activeScene=std::move(replacement);
        else if (returnPending) {
            returnPending = false;
            activeScene = std::move(previousScene);
        }
    }

    void update(double dt) {
        if (activeScene) activeScene->update(dt);
    }

    void render(double fps) {
        if (activeScene) activeScene->render(fps);
    }

    Exploration& explorationFor(const Selection& selection) {
        return explorationByWorld[selection.regionId()];
    }

private:
    std::unordered_map<std::uint64_t, Exploration> explorationByWorld;
    std::unique_ptr<Scene> activeScene;
    std::unique_ptr<Scene> previousScene, replacement;
    bool returnPending = false;
};
