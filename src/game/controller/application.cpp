#include "application.h"
#include "game/i18n/language.h"
#include "start_menu.h"
#include "game/audio/game_music.h"
#include "engine/ui/text.h"
#if defined(SDL_PLATFORM_LINUX) && !defined(SDL_PLATFORM_ANDROID)
#include <SDL3_image/SDL_image.h>
#include "game/core/consts.h"
#endif
#include <cstdio> // For std::snprintf
#include <algorithm> // For std::max

// Global debug counters that can be accessed anywhere in the project via extern
uint32_t g_tilesRendered = 0;
uint32_t g_glyphRectsDrawn = 0;

Application::Application()
    : window(nullptr),
      renderer(nullptr),
      running(false),
      perfFreq(SDL_GetPerformanceFrequency()),
      prevCounter(SDL_GetPerformanceCounter()),
      accumTime(0.0),
      accumFrames(0),
      fpsDisplay(0.0)
{}

Application::~Application() {
    // Scene textures must be released before their renderer.
    sceneManager.setScene(nullptr);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
}

bool Application::init() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }

#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    constexpr SDL_WindowFlags windowFlags = SDL_WINDOW_FULLSCREEN;
    constexpr int width = 640, height = 480;
#else
    constexpr SDL_WindowFlags windowFlags = SDL_WINDOW_RESIZABLE;
    constexpr int width = 960, height = 540;
#endif
    if (!SDL_CreateWindowAndRenderer("Farming Game", width, height, windowFlags, &window, &renderer)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL_CreateWindowAndRenderer failed: %s", SDL_GetError());
        return false;
    }

#if defined(SDL_PLATFORM_LINUX) && !defined(SDL_PLATFORM_ANDROID)
    if (auto* icon=IMG_Load(getAssetPath("assets/morgenhain_icon.png").c_str())) {
        SDL_SetWindowIcon(window,icon);
        SDL_DestroySurface(icon);
    }
#endif
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // Boot default scene
    if (char* directory=SDL_GetPrefPath("Jochengehtab","FarmingGame")) {
        sceneManager.villageDirectory=std::filesystem::path(reinterpret_cast<const char8_t*>(directory));
        SDL_free(directory);
    }
    sceneManager.settings.load(sceneManager.villageDirectory);
    sceneManager.setScene(std::make_unique<StartMenu>(renderer,sceneManager));
    if (windowFlags == SDL_WINDOW_RESIZABLE) SDL_RaiseWindow(window);

    running = true;
    return true;
}

void Application::run() {
    GameMusic music;
    if (!music.start(sceneManager.settings))
        SDL_LogWarn(SDL_LOG_CATEGORY_AUDIO,"Music unavailable: %s",SDL_GetError());
    SDL_Event event;
    bool showDiagnostics = false;

    // Standard scale 2 text using original white color parameters to keep styling consistent
    Text debugText(2, {255, 255, 255, 255}, 1, renderer);

    // Timing accumulators
    double eventAccum = 0.0;
    double updateAccum = 0.0;
    double renderAccum = 0.0;
    double frameAccum = 0.0;

    // Peak frame spike monitoring
    double maxFrameMs = 0.0;
    double maxFrameDisplay = 0.0;

    // Event tracking metrics
    uint32_t eventCountAccum = 0;
    double eventCountDisplay = 0.0;

    // Buffered metric values to show on-screen
    double eventDisplay = 0.0;
    double updateDisplay = 0.0;
    double renderDisplay = 0.0;
    double frameDisplay = 0.0;

    while (running) {
        const Uint64 frameStart = SDL_GetPerformanceCounter();
        const Uint64 now = frameStart;
        const double dt = static_cast<double>(now - prevCounter) / static_cast<double>(perfFreq);
        prevCounter = now;

        // FPS and averages calculation window
        accumTime += dt;
        accumFrames++;
        if (accumTime >= 0.5) {
            fpsDisplay = static_cast<double>(accumFrames) / accumTime;

            // Compute averages in milliseconds
            eventDisplay = (eventAccum / accumFrames) * 1000.0;
            updateDisplay = (updateAccum / accumFrames) * 1000.0;
            renderDisplay = (renderAccum / accumFrames) * 1000.0;
            frameDisplay = (frameAccum / accumFrames) * 1000.0;

            maxFrameDisplay = maxFrameMs;
            eventCountDisplay = static_cast<double>(eventCountAccum) / accumFrames;

            // Reset accumulators
            accumTime = 0.0;
            accumFrames = 0;
            eventAccum = 0.0;
            updateAccum = 0.0;
            renderAccum = 0.0;
            frameAccum = 0.0;
            maxFrameMs = 0.0;
            eventCountAccum = 0;
        }

        // Measure event loop performance and event counts
        const Uint64 startEvents = SDL_GetPerformanceCounter();
        while (SDL_PollEvent(&event)) {
            eventCountAccum++;
            // Global exit conditions
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE &&
                !event.key.repeat && !sceneManager.handlesEscape()) {
                running = false;
            }

            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_F3 && !event.key.repeat)
                showDiagnostics = !showDiagnostics;
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_F11 && !event.key.repeat) {
                const bool fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
                if (!SDL_SetWindowFullscreen(window, !fullscreen))
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Could not switch fullscreen: %s", SDL_GetError());
            }

            // Mouse events use window coordinates, while scenes use renderer pixels.
            if (event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN
                || event.type == SDL_EVENT_MOUSE_BUTTON_UP || event.type == SDL_EVENT_MOUSE_WHEEL)
                SDL_ConvertEventToRenderCoordinates(renderer, &event);
            sceneManager.handleEvent(event);
        }
        const Uint64 endEvents = SDL_GetPerformanceCounter();
        eventAccum += static_cast<double>(endEvents - startEvents) / static_cast<double>(perfFreq);

        // Measure update step performance
        const Uint64 startUpdate = SDL_GetPerformanceCounter();
        sceneManager.update(dt);
        music.update(sceneManager.combatMusic(),sceneManager.settings);
        const Uint64 endUpdate = SDL_GetPerformanceCounter();
        updateAccum += static_cast<double>(endUpdate - startUpdate) / static_cast<double>(perfFreq);

        // Measure rendering block performance (includes scene rendering and presenting)
        const Uint64 startRender = SDL_GetPerformanceCounter();
        SDL_SetRenderDrawColor(renderer, 19, 27, 40, 255);
        SDL_RenderClear(renderer);

        // Draw active scene layer
        sceneManager.render(fpsDisplay);

        if (showDiagnostics) {
            float drawY = 10.0f;
            const auto drawLine = [&](const char* format, auto... values) {
                char buf[128];
                std::snprintf(buf, sizeof(buf), format, values...);
                debugText.drawText(10.0f, drawY, buf, true, {0, 0, 0, 160}, 4);
                drawY += static_cast<float>(debugText.lineHeight() + 6);
            };
            drawLine("FPS: %.1f", fpsDisplay);
            drawLine("%s: %.2f ms (Max: %.2f ms)", i18n::tr("Bildzeit"), frameDisplay, maxFrameDisplay);
            drawLine("%s: %.2f ms (%.1f %s)", i18n::tr("Ereignisse"), eventDisplay, eventCountDisplay, i18n::tr("E/B"));
            drawLine("%s: %.2f ms", i18n::tr("Simulation"), updateDisplay);
            drawLine("%s: %.2f ms", i18n::tr("Darstellung"), renderDisplay);
            drawLine("%s: %u", i18n::tr("Gezeichnete Felder"), g_tilesRendered);
            drawLine("%s: %u", i18n::tr("Schriftrechtecke"), g_glyphRectsDrawn);
        }

        SDL_RenderPresent(renderer);

        const Uint64 endRender = SDL_GetPerformanceCounter();
        renderAccum += static_cast<double>(endRender - startRender) / static_cast<double>(perfFreq);

        // Record overall latency and monitor frame spikes
        const Uint64 frameEnd = SDL_GetPerformanceCounter();
        const double currentFrameTime = static_cast<double>(frameEnd - frameStart) / static_cast<double>(perfFreq);
        frameAccum += currentFrameTime;

        const double currentFrameMs = currentFrameTime * 1000.0;
        if (currentFrameMs > maxFrameMs) {
            maxFrameMs = currentFrameMs;
        }

        if (const int cap=sceneManager.settings.fps) {
            const double remaining=1.0/cap-currentFrameTime;
            if (remaining>0) SDL_DelayNS(static_cast<Uint64>(remaining*1e9));
        }

        // Reset the debug counters for the upcoming frame
        g_tilesRendered = 0;
        g_glyphRectsDrawn = 0;
    }
}
