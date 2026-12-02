#include "skyframe/render/world.hpp"
#include "skyframe/ui/hud.hpp"

#include <raylib.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace {
struct Options {
    long smokeFrames{0};  // > 0: run this many frames without input, then exit (CI smoke test)
};

bool parseOptions(int argc, char** argv, Options& options) {
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            std::puts("usage: skyframe [--frames N]\n"
                      "  --frames N  render N frames with no input, then exit (smoke test)");
            std::exit(0);
        }
        if (arg == "--frames" && i + 1 < argc) {
            char* end = nullptr;
            options.smokeFrames = std::strtol(argv[++i], &end, 10);
            if (end == argv[i] || *end != '\0' || options.smokeFrames <= 0) {
                std::fprintf(stderr, "skyframe: --frames needs a positive integer\n");
                return false;
            }
            continue;
        }
        std::fprintf(stderr, "skyframe: unknown argument '%s' (try --help)\n", argv[i]);
        return false;
    }
    return true;
}
} // namespace

int main(int argc, char** argv) {
    Options options;
    if (!parseOptions(argc, argv, options)) return 2;
    const bool smoke = options.smokeFrames > 0;

    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1600, 900, "Skyframe - Flight Sandbox");
    // The HUD uses fixed-pixel panels; below ~725 px of height the right-hand and bottom
    // panels collide, so the supported minimum matches the 1280x720 target.
    SetWindowMinSize(1024, 720);
    if (!IsWindowReady()) {
        std::fprintf(stderr, "skyframe: could not create a window / OpenGL context\n");
        return 1;
    }
    SetTargetFPS(smoke ? 0 : 60);
    SetExitKey(KEY_NULL);

    skyframe::Simulation simulation;
    skyframe::WorldRenderer world;
    skyframe::Hud hud;
    bool cockpitView = false;

    long frame = 0;
    while (!WindowShouldClose()) {
        if (smoke && frame++ >= options.smokeFrames) break;
        // smoke runs are uncapped, so step the simulation at a fixed 60 Hz for reproducibility
        const double dt = smoke ? 1.0 / 60.0 : static_cast<double>(GetFrameTime());

        if (smoke && frame == options.smokeFrames / 2) simulation.dropBomb();  // exercise ordnance paths
        if (!hud.capturesKeyboard()) {
            if (IsKeyPressed(KEY_ESCAPE)) break;
            if (IsKeyPressed(KEY_SPACE) && !simulation.replay().isPlaying()) simulation.setPaused(!simulation.paused());
            if (IsKeyPressed(KEY_R)) {
                simulation.stopReplay();
                simulation.reset();
            }
            if (IsKeyPressed(KEY_C)) cockpitView = !cockpitView;
            if (IsKeyPressed(KEY_P)) simulation.startReplay();
            if (IsKeyPressed(KEY_O)) simulation.stopReplay();
            if (IsKeyPressed(KEY_X)) simulation.dropBomb();
            world.setLookBack(IsKeyDown(KEY_L));
            if (IsKeyPressed(KEY_Z)) simulation.cycleBomb(IsKeyDown(KEY_LEFT_SHIFT) ? -1 : 1);
        }

        if (!hud.capturesKeyboard() && !simulation.aircraft().flightEnded() && !simulation.replay().isPlaying()) {
            skyframe::FlightControls& controls = simulation.aircraft().controls();
            controls.pitch = (IsKeyDown(KEY_W) ? 1.0 : 0.0) - (IsKeyDown(KEY_S) ? 1.0 : 0.0);
            controls.roll = (IsKeyDown(KEY_D) ? 1.0 : 0.0) - (IsKeyDown(KEY_A) ? 1.0 : 0.0);
            controls.yaw = (IsKeyDown(KEY_E) ? 1.0 : 0.0) - (IsKeyDown(KEY_Q) ? 1.0 : 0.0);
            if (IsKeyDown(KEY_EQUAL) || IsKeyDown(KEY_KP_ADD)) controls.throttle += 0.32 * dt;
            if (IsKeyDown(KEY_MINUS) || IsKeyDown(KEY_KP_SUBTRACT)) controls.throttle -= 0.32 * dt;
            controls.throttle = skyframe::clamp(controls.throttle, 0.0, 1.0);
            if (IsKeyPressed(KEY_G)) controls.gearDown = !controls.gearDown;
            if (IsKeyPressed(KEY_F)) controls.flaps = skyframe::nextFlapSetting(controls.flaps);
            if (IsKeyPressed(KEY_V)) controls.spoilers = !controls.spoilers;
            if (IsKeyPressed(KEY_B)) controls.parkingBrake = !controls.parkingBrake;
        }

        simulation.update(dt);
        const skyframe::ReplayFrame* replayFrame = simulation.replay().isPlaying()
            ? simulation.replay().currentFrame() : nullptr;

        BeginDrawing();
        world.draw(simulation, replayFrame, cockpitView);
        hud.draw(simulation, cockpitView, replayFrame);
        DrawFPS(GetScreenWidth() - 430, 14);  // free space between the title and aircraft panels
        EndDrawing();
    }

    CloseWindow();
    if (smoke) std::printf("skyframe: smoke test rendered %ld frames\n", options.smokeFrames);
    return 0;
}
