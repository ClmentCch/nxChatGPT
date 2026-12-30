// État de l'application nxChatGPT 1.0.1 : un écran d'accueil natif qui ouvre le
// site de chat ChatGPT dans le navigateur intégré de la Nintendo Switch
// (applet Web du système). Aucune clé API n'est demandée.
#pragma once

#include <string>

#include "platform.hpp"
#include "render.hpp"

class App {
public:
    bool init(std::string* error);
    void shutdown();
    // Handles input and draws one frame.
    void step(const platform::InputFrame& in, float dt);
    bool running() const { return running_; }

private:
    ui::Renderer renderer_;
    bool running_ = true;
    bool autoOpened_ = false;
    double time_ = 0.0;
    std::string status_;  // message shown after the browser closes
    std::string error_;   // launch or loading error

    void openSite();
    void renderHome();
};
