#include <cstdlib>
#include <exception>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>
#include <SDL2/SDL.h>
#include "AssetSetupPrompt.h"
#include "Screen.h"
#include "screens/MainMenuScreen.h"
#include "screens/OpeningCinematicScreen.h"
#include "Dialog.h"
#include "DialogRenderer.h"
#include "FontManager.h"
#include "LabelManager.h"
#include "TextCache.h"
#include "AssetManager.h"
#include "SoundManager.h"
#include "platform_amiga_settings.h"
#include "platform_amiga_sleep.h"
#include "platform_amiga_windows.h"
#include "platform_amiga_panes.h"
#include "screens/GameScreen.h"
#include "platform_amiga_upscale.h"
#include "LoadingScreen.h"
#include "game/AssetSetup.h"
#include "game/ClientConfig.h"
#include "game/OptionRegistry.h"
#include "game/RandomSeed.h"
#include "colonize/GameData.h"
#include "Version.h"
#ifdef __amigaos__
#include "platform_amiga_sizes.h"
#endif

// Screen dimensions (2x original 320x200)
constexpr int SCREEN_WIDTH = 640;
constexpr int SCREEN_HEIGHT = 400;

#ifdef __amigaos__
unsigned long __stack = 1000000;
// Started from Workbench, libnix would open a console window for everything the
// game prints: send it nowhere. A shell start still shows or redirects it.
extern "C" char* __stdiowin;
char* __stdiowin = const_cast<char*>("NIL:");
#endif
#if defined(__amigaos__) && !defined(__MORPHOS__)
namespace Viceroy { void amigaFixCtype(); } // AmigaCtype.cpp
#endif

int main(int argc, char** argv) {
#if defined(__amigaos__) && !defined(__MORPHOS__)
    Viceroy::amigaFixCtype();
#endif
#ifdef __amigaos__
    // abort() would leave the SDL audio task running in unloaded code (guru)
    std::set_terminate([] {
        try {
            if (auto e = std::current_exception()) std::rethrow_exception(e);
        } catch (const std::exception& error) {
            std::cerr << "Unhandled error: " << error.what() << std::endl;
            std::cout << "Unhandled error: " << error.what() << std::endl;
        } catch (...) {
        }
        SDL_Quit();
        std::exit(20);
    });
#endif
    Viceroy::seedStdRand();

    // Parse arguments for assets path, extension directories, config path, and window resolution
    std::string cliAssetsPath;
    std::string vsvSavesPathOverride;
    std::string configPath;
    std::vector<std::string> userExtDirs;
    int windowWidth = SCREEN_WIDTH;
    int windowHeight = SCREEN_HEIGHT;
    bool cliResolutionOverride = false;
#ifdef __amigaos__
    int mapField = 0;
    std::string windowsMode, amigaData;
#endif

    std::vector<std::string> args;
#ifdef __amigaos__
    // Settings written by ViceroyConfig; real command line arguments override them
#ifdef __MORPHOS__
    args = Viceroy::amigaSettingsArguments("PROGDIR:viceroy-morphos.cfg");
#else
    args = Viceroy::amigaSettingsArguments("PROGDIR:viceroy-amiga.cfg");
#endif
#endif
    if (argc > 1) { // a Workbench start has argc 0
        args.insert(args.end(), argv + 1, argv + argc);
    }

    for (const std::string& arg : args) {
        if (arg == "--native" || arg == "--1x" || arg == "--320x200") {
            windowWidth = 320;
            windowHeight = 200;
            cliResolutionOverride = true;
        } else if (arg == "--2x") {
            windowWidth = 640;
            windowHeight = 400;
            cliResolutionOverride = true;
        } else if (arg == "--3x") {
            windowWidth = 960;
            windowHeight = 600;
            cliResolutionOverride = true;
#ifdef __amigaos__
        } else if (arg.rfind("--fonts=", 0) == 0) {
            Viceroy::amigaSetSmoothFonts(arg.substr(8) == "smooth");
        } else if (arg.rfind("--windows=", 0) == 0) {
            windowsMode = arg.substr(10);
        } else if (arg.rfind("--backdrop=", 0) == 0) {
            amigaData = arg.substr(11);
        } else if (arg.rfind("--field=", 0) == 0) {
            mapField = std::atoi(arg.c_str() + 8);
#endif
        } else if (arg.rfind("--assets=", 0) == 0) {
            cliAssetsPath = arg.substr(9);
        } else if (arg.rfind("--saves=", 0) == 0) {
            vsvSavesPathOverride = arg.substr(8);
        } else if (arg.rfind("--ext=", 0) == 0) {
            std::string extDir = arg.substr(6);
            if (!extDir.empty()) {
                userExtDirs.push_back(std::move(extDir));
            }
        } else if (arg.rfind("--config=", 0) == 0) {
            configPath = arg.substr(9);
        } else if (arg[0] != '-') {
            cliAssetsPath = arg;
        }
    }

    // Load global client config before window creation so resolution/fullscreen apply cleanly
    Viceroy::ClientConfig clientConfig;
    const std::string resolvedConfigPath =
        configPath.empty() ? Viceroy::ClientConfig::defaultConfigPath() : configPath;
    if (!clientConfig.load(resolvedConfigPath)) {
        std::cerr << "Warning: Could not load client config from " << resolvedConfigPath << std::endl;
    }
    std::string assetsPath = clientConfig.resolveAssetsPath(cliAssetsPath);
    if (!assetsPath.empty() && assetsPath.back() != '/' && assetsPath.back() != ':' && assetsPath.back() != '\\') {
        assetsPath += '/';
    }
    if (!cliResolutionOverride) {
        windowWidth = clientConfig.getWindowWidth();
        windowHeight = clientConfig.getWindowHeight();
    }

    // Discover the primary built-in extensions/ directory (avoid double-merging build/extensions + ./extensions)
    Colonize::ExtensionLoadOptions extOptions;
    {
        namespace fs = std::filesystem;
        std::vector<fs::path> candidates = {fs::path("extensions")};
        if (argc > 0 && argv && argv[0]) {
            std::error_code ec;
            fs::path exeDir = fs::weakly_canonical(fs::path(argv[0]), ec).parent_path();
            if (!exeDir.empty()) {
                candidates.push_back(exeDir / "extensions");
                candidates.push_back(exeDir / ".." / "extensions");
                candidates.push_back(exeDir / ".." / ".." / "extensions");
                candidates.push_back(exeDir / ".." / "Resources" / "extensions");
                candidates.push_back(exeDir / ".." / "share" / "Viceroy" / "extensions");
            }
        }
        for (const auto& candidate : candidates) {
            std::error_code ec;
            if (fs::exists(candidate, ec) && fs::is_directory(candidate, ec)) {
                fs::path canonical = fs::weakly_canonical(candidate, ec);
                std::string key = ec ? candidate.lexically_normal().string() : canonical.string();
                extOptions.builtinOverlayDirs.push_back(std::move(key));
                break;
            }
        }
    }
    extOptions.userOverlayDirs = std::move(userExtDirs);

    std::cout << "Viceroy " << Viceroy::VERSION_FULL << " (" << Viceroy::BUILD_DATE << ")" << std::endl;
    std::cout << "Starting with resolution " << windowWidth << "x" << windowHeight << std::endl;

#if defined(__APPLE__) && defined(SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES)
    // Use borderless desktop fullscreen rather than a native macOS Fullscreen Space:
    // prevents vertical mouse coordinate offsets under sdl2-compat/SDL3 and keeps
    // the macOS menu bar from sliding down over the top in-game menu bar.
    SDL_SetHint(SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES, "0");
#endif

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_AUDIO) < 0) {
        std::cerr << "Error during SDL2 Initialization: " << SDL_GetError() << std::endl;
        return 1;
    }

    {
        const char* envAssetsPtr = std::getenv("VICEROY_ASSETS_PATH");
        const bool hasExplicitAssetsOverride =
            !cliAssetsPath.empty() || (envAssetsPtr != nullptr && *envAssetsPtr != '\0');

        if (hasExplicitAssetsOverride) {
            const auto val = Viceroy::resolveSourceAssetsDirectory(assetsPath);
            if (!val.valid) {
                std::string missing;
                for (size_t i = 0; i < val.missingRequiredFiles.size(); ++i) {
                    if (i > 0) missing += ", ";
                    missing += val.missingRequiredFiles[i];
                }
                const std::string msg =
                    "Specified Colonization assets directory is invalid or missing required files:\n" +
                    assetsPath + "\n\nMissing: " + missing;
                std::cerr << "Error: " << msg << std::endl;
                SDL_ShowSimpleMessageBox(
                    SDL_MESSAGEBOX_ERROR,
                    "Viceroy - Invalid Assets Directory",
                    msg.c_str(),
                    nullptr);
                SDL_Quit();
                return 1;
            }
            assetsPath = val.resolvedDir.string();
        } else if (assetsPath.empty() || !Viceroy::validateAssetsDirectory(assetsPath).valid) {
            std::string initialError;
            std::string initialPromptPath = clientConfig.getAssetsPath();
            if (!initialPromptPath.empty()) {
                initialError = "Previously configured folder is invalid or missing required files.";
            } else if (const auto detected = Viceroy::detectInstalledAssetsDirectory()) {
                initialPromptPath = detected->string();
            }
            const auto setupRes = Viceroy::promptForAssetsSetup(
                Viceroy::ClientConfig::defaultAssetsDir(),
                resolvedConfigPath,
                initialPromptPath,
                initialError);
            if (!setupRes.accepted) {
                SDL_Quit();
                return 0;
            }
            if (setupRes.copiedToDefaultDir) {
                clientConfig.setAssetsPath("");
                clientConfig.save();
            } else {
                clientConfig.setAssetsPath(setupRes.resolvedAssetsPath);
                clientConfig.save();
            }
            assetsPath = setupRes.resolvedAssetsPath;
        }

        if (!assetsPath.empty() && assetsPath.back() != '/' && assetsPath.back() != ':' && assetsPath.back() != '\\') {
            assetsPath += '/';
        }
    }

    const char* scaleHint =
        (clientConfig.getScalingFilterMode() == Viceroy::ScalingFilterMode::Linear)
            ? "linear"
            : "nearest";
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, scaleHint);

    Uint32 windowFlags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE;
    const bool startFullscreen = !cliResolutionOverride && clientConfig.isFullscreen();
#ifdef __amigaos__
    // the AmigaOS SDL opens its screen when the window is created
    if (startFullscreen) {
        windowFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
#endif

#ifdef __amigaos__
    if (windowsMode == "workbench" || windowsMode == "screen") {
        if (Viceroy::amigaStartWindows(windowsMode == "screen", amigaData)) {
            windowFlags = SDL_WINDOW_SHOWN; // several windows of one fixed size
            Viceroy::amigaFitWindows(windowWidth, windowHeight);
        } else {
            std::cerr << "Windows need a screen of 15 bits or more: using one window" << std::endl;
        }
    }
#endif

    int createW = windowWidth, createH = windowHeight;
#ifdef __amigaos__
    int windowsScale = 1;
    if (Viceroy::amigaWindowed()) {
        Viceroy::amigaWindowCanvas(createW, createH, windowsScale);
    }
#ifdef __MORPHOS__
    if (Viceroy::amigaWindowed()) {
        windowFlags = SDL_WINDOW_HIDDEN; // the game opens the windows itself
    }
#endif
#endif
    SDL_Window* window = SDL_CreateWindow(
        "Colonization - Viceroy", 
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 
        createW, createH, 
        windowFlags
    );
    if (window == nullptr) {
        std::cerr << "Error during window creation: " << SDL_GetError() << std::endl;
        SDL_Quit();
        return 1;
    }
#ifndef __amigaos__
    if (startFullscreen) {
        SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN_DESKTOP);
    }
#endif
#ifdef __amigaos__
    if (Viceroy::amigaWindowed()) {
        Viceroy::amigaSetLogicalSize(window, windowWidth, windowHeight, windowsScale);
    }
    Viceroy::amigaArrangeWindows(window, nullptr);
#endif
    // Start with text input inactive; ScreenManager enables SDL_StartTextInput() on demand
    // whenever a dialog or screen has a focused text input field.
    SDL_StopTextInput();

    Uint32 rendererFlags = SDL_RENDERER_ACCELERATED;
    if (clientConfig.isVSyncEnabled()) {
        rendererFlags |= SDL_RENDERER_PRESENTVSYNC;
    }
    SDL_Renderer* renderer = nullptr;
#ifdef __amigaos__
    // tile size relative to the interface on the map screen; below 1 shows more
    float mapTileFactor = 1.0f;
    {
        const int fit = std::min(windowWidth / 320, windowHeight / 200);
        if (mapField > 0 && fit >= 2 && !Viceroy::amigaWindowed()) {
            const int tile = std::max(1, fit - mapField);
            mapTileFactor = static_cast<float>(tile) / static_cast<float>(fit);
        }
    }
    renderer = Viceroy::amigaCreateUpscaledRenderer(window, mapTileFactor < 1.0f || Viceroy::amigaWindowed());
    if (renderer != nullptr) {
        clientConfig.setUiScale(Viceroy::amigaWindowed() ? windowsScale : 0);
        Viceroy::amigaUseSmallFrame(renderer, true); // loading screen and menus
    }
    clientConfig.setSmoothMouseWheelZoomEnabled(true);
#endif
    if (renderer == nullptr) {
        renderer = SDL_CreateRenderer(window, -1, rendererFlags);
    }
    if (renderer == nullptr) {
        // Fallback without VSYNC if driver fails
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    }
    if (renderer == nullptr) {
        // Targets without any accelerated driver (e.g. AmigaOS)
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (renderer == nullptr) {
        std::cerr << "Error during renderer creation: " << SDL_GetError() << std::endl;
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    auto failStartup = [&](const std::string& message) {
        std::cerr << "Error: " << message << std::endl;
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Viceroy Startup Error", message.c_str(), window);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    };

    // Create font manager (shared across components)
    auto fontManager = std::make_shared<Viceroy::FontManager>();
    fontManager->setAssetsPath(assetsPath);
    if (!fontManager->loadStandardFonts()) {
        return failStartup("Could not load standard fonts from " + assetsPath);
    }
    if (!fontManager->loadDefaultPalette()) {
        return failStartup("Could not load default palette from " + assetsPath);
    }

    // Slow machines: show progress instead of an empty window while loading.
    std::unique_ptr<Viceroy::LoadingScreen> loading;
    Uint32 loadStart = SDL_GetTicks();
    auto progress = [&](int percent, const char* next) {
#ifdef __amigaos__
        if (!loading) {
            return;
        }
        std::cout << "[Load] " << (SDL_GetTicks() - loadStart) << " ms: " << next << std::endl;
        SDL_PumpEvents();
        loading->draw(percent);
        if (!Viceroy::amigaPresentUpscaled(window, renderer))
            SDL_RenderPresent(renderer);
#else
        (void)percent;
        (void)next;
#endif
    };
#ifdef __amigaos__
    loading = std::make_unique<Viceroy::LoadingScreen>(renderer, assetsPath, fontManager);
#endif
    progress(5, "game data");

    // Load structured game data once (merging *.EXT overlays) and share with all screens.
    // Dialogs and labels are now sourced from this parsed data.
    auto gameData = std::make_shared<Colonize::GameData>();
    if (!gameData->load(assetsPath, extOptions)) {
        return failStartup("Could not load required game data from " + assetsPath);
    }

    progress(20, "texts");

    Viceroy::DialogManager dialogManager;
    dialogManager.loadFromTextFile(gameData->getGameText());
    if (dialogManager.getDialogNames().empty()) {
        return failStartup("Could not initialize dialogs from parsed GAME.TXT data");
    }
    std::cout << "Loaded " << dialogManager.getDialogNames().size() << " dialogs from GAME.TXT" << std::endl;

    Viceroy::LabelManager labelManager;
    labelManager.loadFromTextFile(gameData->getLabels());
    if (labelManager.getSectionNames().empty()) {
        return failStartup("Could not initialize labels from parsed LABELS.TXT data");
    }
    std::cout << "Loaded " << labelManager.getSectionNames().size() << " label sections from LABELS.TXT" << std::endl;

    {
    // Create dialog renderer using actual renderer output size (important when starting in fullscreen)
    int initialRenderW = windowWidth;
    int initialRenderH = windowHeight;
    SDL_GetRendererOutputSize(renderer, &initialRenderW, &initialRenderH);
    Viceroy::DialogRenderer dialogRenderer(renderer, initialRenderW, initialRenderH);
    dialogRenderer.setPalette(fontManager->getPalette());
    dialogRenderer.setFontManager(fontManager);

    // Create asset manager (textures are converted to true RGB at load time)
    Viceroy::AssetManager assetManager;
    assetManager.initialize(renderer, assetsPath);
    assetManager.setDefaultPalette(fontManager->getPalette());
    
    // Connect dialog renderer to asset manager for wood tile backgrounds
    dialogRenderer.setAssetManager(&assetManager);

    // Create shared text cache for rendered text textures
    auto textCache = std::make_shared<Viceroy::TextCache>();

    progress(30, "sound");

    // Create and initialize sound manager (COLDIG.BIN sound effects and music)
    Viceroy::SoundManager soundManager;
    // Converting the sound effects is most of the loading time: move the bar along.
    int shown = 30;
    const auto soundProgress = [&](float done) {
        const int percent = 30 + static_cast<int>(done * 60.0f);
        if (percent >= shown + 3) {
            shown = percent;
            progress(percent, "sound effects");
        }
    };
    if (!soundManager.initialize(assetsPath, soundProgress)) {
        std::cerr << "Warning: Could not initialize sound manager from " << assetsPath << std::endl;
    }
    soundManager.syncFromClientConfig(clientConfig);

    progress(92, "screens");

    // Register declarative Viceroy options
    Viceroy::OptionRegistry optionRegistry;
    optionRegistry.registerBuiltinViceroyOptions();

    // Create screen manager and configure shared resources
    Viceroy::ScreenManager screenManager;
    screenManager.setWindow(window);
    screenManager.setRenderer(renderer);
    screenManager.setDialogManager(&dialogManager);
    screenManager.setDialogRenderer(&dialogRenderer);
    screenManager.setLabelManager(&labelManager);
    screenManager.setAssetManager(&assetManager);
    screenManager.setSoundManager(&soundManager);
    screenManager.setClientConfig(&clientConfig);
    screenManager.setOptionRegistry(&optionRegistry);
    screenManager.setGameData(gameData);
    screenManager.setFontManager(fontManager);
    screenManager.setPalette(fontManager->getPalette());
    screenManager.setTextCache(textCache);
    screenManager.setAssetsPath(assetsPath);
    if (!vsvSavesPathOverride.empty()) {
        screenManager.setVsvSavesPath(vsvSavesPathOverride);
    }
    screenManager.refreshDisplayMetrics();

    // Push MainMenuScreen as the root screen underneath, and OpeningCinematicScreen on top unless skipped
    const bool showOpeningCinematic = !clientConfig.isSkipOpeningCinematicEnabled();
    screenManager.pushScreen(std::make_unique<Viceroy::MainMenuScreen>(showOpeningCinematic));
    if (showOpeningCinematic) {
        screenManager.pushScreen(std::make_unique<Viceroy::OpeningCinematicScreen>());
    }
    screenManager.applyPendingTransitions();
    // the opening is a film: the window gets its size gadget when it is over
    bool sizeLocked = showOpeningCinematic;
    bool sizeFixed = false;
#ifdef __amigaos__
    // the large frame for more map is made once, at the size the window opens with
    sizeFixed = Viceroy::amigaLargeFrame() && !Viceroy::amigaWindowed();
#ifdef __MORPHOS__
    if (Viceroy::amigaWindowed()) {
        sizeLocked = false; // touching the hidden SDL window would open it
    }
#endif
#endif
    if (sizeLocked || sizeFixed) {
        SDL_SetWindowResizable(window, SDL_FALSE);
    }
    progress(100, "done");
    loading.reset();

    // Main loop
    bool running = true;
    bool windowSizeDirty = false;
    Uint32 lastTime = SDL_GetTicks();
    
    constexpr Uint32 TARGET_FRAME_MS = 16; // ~60 FPS cap fallback
#ifdef __amigaos__
    int pendingFrames = 2; // frames still to draw
    uint64_t shownStamp = 0;
    const Viceroy::Screen* shownScreen = nullptr;
#endif
    while (running && screenManager.hasScreens()) {
        Uint32 frameStart = SDL_GetTicks();
        float deltaTime = std::min((frameStart - lastTime) / 1000.0f, 0.1f);
        lastTime = frameStart;
        
        // Process events
#ifdef __MORPHOS__
        if (Viceroy::amigaWindowed()) {
            Viceroy::amigaPanesPump();
        }
#endif
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
#ifdef __amigaos__
            pendingFrames = 2;
#endif
            if (event.type == SDL_QUIT) {
                running = false;
                break;
            }
            
            if (event.type == SDL_WINDOWEVENT && 
                (event.window.event == SDL_WINDOWEVENT_RESIZED ||
                 event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)) {
                const Uint32 flags = SDL_GetWindowFlags(window);
                const bool isFullscreenNow =
                    (flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP)) != 0;
#ifdef __amigaos__
                if (event.window.event == SDL_WINDOWEVENT_RESIZED && !isFullscreenNow) {
                    Viceroy::amigaSnapWindow(window, event.window.data1, event.window.data2);
                }
#endif
                if (event.window.event == SDL_WINDOWEVENT_RESIZED &&
                    !isFullscreenNow &&
                    event.window.data1 >= 320 && event.window.data2 >= 200 &&
                    (event.window.data1 != clientConfig.getWindowWidth() ||
                     event.window.data2 != clientConfig.getWindowHeight())) {
                    clientConfig.setWindowSize(event.window.data1, event.window.data2);
                    windowSizeDirty = true;
                }
                screenManager.refreshDisplayMetrics();
                if (auto* cur = screenManager.getCurrentScreen()) {
                    const SDL_Rect vp = screenManager.getViewportForScreen(*cur);
                    dialogRenderer.setViewportSize(
                        vp.w, vp.h,
                        screenManager.getScaleXForScreen(*cur),
                        screenManager.getScaleYForScreen(*cur));
                } else {
                    dialogRenderer.setScreenSize(event.window.data1, event.window.data2);
                }
                textCache->clear();
            }
            
#ifdef __amigaos__
            if (event.type == SDL_WINDOWEVENT) {
                Viceroy::amigaInvalidateUpscaled();
            }
#endif
            Viceroy::ScreenResult result = screenManager.handleEvent(event);
            if (result == Viceroy::ScreenResult::Exit) {
                running = false;
            }
        }

        // Update
        if (running) {
            Viceroy::ScreenResult result = screenManager.update(deltaTime);
            if (result == Viceroy::ScreenResult::Exit) {
                running = false;
            }
        }
        if (sizeLocked && !dynamic_cast<Viceroy::OpeningCinematicScreen*>(
                              screenManager.getCurrentScreen())) {
            sizeLocked = false;
            SDL_SetWindowResizable(window, sizeFixed ? SDL_FALSE : SDL_TRUE);
        }

        // Render
#ifdef __amigaos__
        // A turn based game: drawing the same picture again only takes the
        // processor away from everything else.
        if (running) {
            auto* top = screenManager.getCurrentScreen();
            const uint64_t stamp = top ? top->animationStamp() : 0;
            if (stamp == 0) {
                pendingFrames = 2; // and once more when the animation is over
            } else if (stamp != shownStamp || top != shownScreen) {
                pendingFrames = std::max(pendingFrames, 1);
            }
            shownStamp = stamp;
            shownScreen = top;
        }
        const bool drawing = running && pendingFrames > 0;
        if (drawing) {
            --pendingFrames;
#else
        if (running) {
#endif
#ifdef __amigaos__
            if (Viceroy::amigaLargeFrame()) {
                // only the map screen itself is drawn at the window size
                auto* top = screenManager.getCurrentScreen();
                const bool map = top && top->isResponsiveFullWindow();
                Viceroy::amigaUseSmallFrame(renderer, !map);
                static int lastMap = -1;
                if (lastMap != static_cast<int>(map)) {
                    lastMap = map;
                    clientConfig.setMapTileFactor(map ? mapTileFactor : 1.0f);
                    screenManager.refreshDisplayMetrics();
                    if (top) {
                        const SDL_Rect vp = screenManager.getViewportForScreen(*top);
                        dialogRenderer.setViewportSize(vp.w, vp.h,
                                                       screenManager.getScaleXForScreen(*top),
                                                       screenManager.getScaleYForScreen(*top));
                    }
                }
            }
#endif
#ifdef __amigaos__
            bool recentreMap = false;
            dialogRenderer.setInMapWindows(Viceroy::amigaWindowed() &&
                dynamic_cast<Viceroy::GameScreen*>(screenManager.getCurrentScreen()) != nullptr);
            if (Viceroy::amigaWindowsResized(window, screenManager.getCurrentScreen(), recentreMap)) {
                screenManager.refreshDisplayMetrics();
                if (auto* top = screenManager.getCurrentScreen()) {
                    const SDL_Rect vp = screenManager.getViewportForScreen(*top);
                    dialogRenderer.setViewportSize(vp.w, vp.h,
                                                   screenManager.getScaleXForScreen(*top),
                                                   screenManager.getScaleYForScreen(*top));
                    if (recentreMap) {
                        static_cast<Viceroy::GameScreen*>(top)->recentreMap();
                    }
                }
            }
            Viceroy::amigaBeginPopups();
#endif
            screenManager.render(renderer);
#ifdef __amigaos__
            Viceroy::amigaArrangeWindows(window, screenManager.getCurrentScreen());
            if (!Viceroy::amigaPresentUpscaled(window, renderer))
#endif
            SDL_RenderPresent(renderer);
        }
        
        Uint32 frameElapsed = SDL_GetTicks() - frameStart;
#ifdef __amigaos__
        if (drawing) {
            // a short precise pause; after a slow frame still a little one, or
            // the game would leave nothing to programs of lower priority
            Viceroy::amigaSleep(frameElapsed < TARGET_FRAME_MS ? TARGET_FRAME_MS - frameElapsed : 2);
        } else {
            SDL_Delay(TARGET_FRAME_MS); // nothing to show: the coarse pause will do
        }
#else
        if (frameElapsed < TARGET_FRAME_MS) {
            SDL_Delay(TARGET_FRAME_MS - frameElapsed);
        }
#endif
    }

    if (windowSizeDirty) {
        clientConfig.save();
    }
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    
    return 0;
}