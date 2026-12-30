// nxChatGPT - native ChatGPT client for Nintendo Switch.
#include <SDL.h>

#include <cstdio>
#include <string>

#include "app.hpp"
#include "platform.hpp"

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    App app;
    std::string error;
    if (!app.init(&error)) {
        // Best effort: show the failure in the SDL log and exit cleanly.
        SDL_Log("nxChatGPT: initialisation failed: %s", error.c_str());
        platform::shutdownNetwork();
        platform::shutdownStorage();
        return 1;
    }

    SDL_Log("nxChatGPT 1.0.1 started");

    Uint64 last = SDL_GetPerformanceCounter();
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());

    while (app.running()) {
        platform::InputFrame in;
        platform::pollSdl(in);
        platform::pollPad(in);

        Uint64 now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>(static_cast<double>(now - last) / freq);
        last = now;

        app.step(in, dt);
    }

    app.shutdown();
    return 0;
}
