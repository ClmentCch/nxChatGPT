// Application state machine and user interface of nxChatGPT.
#pragma once

#include <string>
#include <vector>

#include "core/core.hpp"
#include "platform.hpp"
#include "render.hpp"

class App {
public:
    bool init(std::string* error);
    void shutdown();
    // Handles input, networking and draws one frame.
    void step(const platform::InputFrame& in, float dt);
    bool running() const { return running_; }

private:
    enum class Screen { Chat, Settings, History };
    enum class Modal { None, Quit, DeleteConversation };

    struct ChatEntry {
        enum class Kind { User, Assistant, Pending, Error };
        Kind kind = Kind::Assistant;
        std::vector<core::TextLine> lines;
        int x = 0, w = 0, h = 0;
        int y = 0;  // top position in scroll content
        int textX = 0;
        int textW = 0;
        int padX = 18, padY = 14;
    };

    struct ChatLayout {
        std::vector<ChatEntry> entries;
        int totalHeight = 0;
    };

    struct RepeatState {
        bool armed = false;
        float timer = 0.0f;
    };

    // Core state.
    ui::Renderer renderer_;
    core::Config config_;
    std::vector<core::Conversation> convs_;
    std::string activeId_;
    platform::HttpRequest http_;
    bool running_ = true;
    double time_ = 0.0;
    int idBump_ = 0;

    // Chat screen.
    Screen screen_ = Screen::Chat;
    Modal modal_ = Modal::None;
    std::string deleteId_;
    int chatFocus_ = 0;  // 0 input, 1 send/stop, 2 retry
    std::string draft_;
    std::string chatError_;
    bool generating_ = false;
    std::string pendingConvId_;
    bool needScrollBottom_ = true;
    double scrollY_ = 0.0;
    double scrollTarget_ = 0.0;
    std::string layoutKey_;
    ChatLayout layout_;

    // Settings screen.
    int setSel_ = 0;

    // History screen.
    std::vector<std::string> histOrder_;
    int histSel_ = 0;
    double histScrollY_ = 0.0;
    double histScrollTarget_ = 0.0;

    // Toast.
    std::string toast_;
    double toastUntil_ = 0.0;

    // Input repeaters.
    RepeatState repUp_, repDown_, repLeft_, repRight_, repZL_, repZR_;

    // Helpers.
    core::Conversation* activeConv();
    core::Conversation* findConv(const std::string& id);
    core::Conversation& ensureConversation();
    void saveConversations();
    void saveConfigNow();
    void showToast(const std::string& msg);
    void invalidateLayout();
    void ensureLayout();
    void rebuildLayout();
    double maxScroll() const;
    void clampScroll();

    bool startRequest(const core::Conversation& conv);
    void cancelGeneration(const std::string& errorMessage);
    void handleHttpDone();
    void sendDraft();
    void newConversation();
    void openHistory();
    void activateSetting(int row);

    void handleModal(const platform::InputFrame& in);
    void handleChat(const platform::InputFrame& in, float dt);
    void handleSettings(const platform::InputFrame& in, float dt);
    void handleHistory(const platform::InputFrame& in, float dt);
    void updateScroll(float dt);

    void renderChat();
    void renderSettings();
    void renderHistory();
    void renderModal();
    void renderToast();

    void drawEntry(const ChatEntry& e, int topY, double scroll);
    void drawMessageLines(const ChatEntry& e, int textLeft, int top, int maxTextW, ui::Color base, ui::Color quoteColor);
    void drawTopBar(const std::string& title, const std::vector<std::pair<std::string, std::string>>& hints);
    int drawKeyHint(int x, int y, const std::string& key, const std::string& label, bool rightAligned);
    bool stepRepeat(bool edge, bool held, RepeatState& r, float dt);
};
