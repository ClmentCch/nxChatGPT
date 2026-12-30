#include "app.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

using ui::Color;
using ui::rgba;

constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr int kTopH = 64;
constexpr int kInputTop = 612;
constexpr int kViewH = kInputTop - kTopH;
constexpr int kContentLeft = 28;
constexpr int kContentRight = kWidth - 28;
constexpr int kAvatarCx = 45;
constexpr int kRowH = 86;
constexpr int kCardH = 76;

const Color kBg = rgba(15, 15, 16);
const Color kUserBubble = rgba(47, 48, 52);
const Color kAssistantBubble = rgba(29, 31, 35);
const Color kText = rgba(255, 255, 255);
const Color kAssistantText = rgba(236, 237, 238);
const Color kMuted = rgba(142, 146, 154);
const Color kFaint = rgba(110, 114, 122);
const Color kAccent = rgba(16, 163, 127);
const Color kCard = rgba(25, 26, 29);
const Color kCardSel = rgba(35, 37, 42);
const Color kBorder = rgba(255, 255, 255, 24);
const Color kCodeBg = rgba(10, 11, 13);
const Color kInlineCodeBg = rgba(46, 49, 56);
const Color kInlineCode = rgba(240, 212, 154);
const Color kQuoteBar = rgba(92, 96, 104);
const Color kErrorBg = rgba(43, 28, 31);
const Color kErrorBorder = rgba(140, 58, 66);
const Color kErrorText = rgba(255, 198, 198);
const Color kDanger = rgba(192, 57, 43);

template <typename T>
T clampT(T v, T lo, T hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

void drawSpark(ui::Renderer& r, float cx, float cy, float R, Color c) {
    float pts[8][2];
    for (int i = 0; i < 8; ++i) {
        float ang = -1.5707963f + i * 0.78539816f;
        float rad = (i % 2 == 0) ? R : R * 0.30f;
        pts[i][0] = cx + std::cos(ang) * rad;
        pts[i][1] = cy + std::sin(ang) * rad;
    }
    for (int i = 0; i < 8; ++i) {
        int j = (i + 1) % 8;
        r.fillTriangle(cx, cy, pts[i][0], pts[i][1], pts[j][0], pts[j][1], c);
    }
}

std::string fitText(ui::Renderer& r, ui::Font f, const std::string& text, int maxW) {
    if (maxW <= 0) return "";
    if (r.textWidth(f, text) <= maxW) return text;
    const std::string ell = "\xE2\x80\xA6";
    std::string out;
    size_t i = 0;
    while (i < text.size()) {
        size_t len = core::utf8SeqLen(text, i);
        std::string next = out + text.substr(i, len);
        if (r.textWidth(f, next + ell) > maxW) break;
        out = next;
        i += len;
    }
    return out + ell;
}

std::string tailToWidth(ui::Renderer& r, ui::Font f, const std::string& text, int maxW) {
    if (r.textWidth(f, text) <= maxW) return text;
    size_t i = 0;
    while (i < text.size()) {
        size_t len = core::utf8SeqLen(text, i);
        if (r.textWidth(f, text.substr(i)) <= maxW) break;
        i += len;
    }
    return text.substr(i);
}

std::string singleLine(const std::string& s) {
    std::string out;
    bool prevSpace = false;
    for (char c : s) {
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        if (c == ' ') {
            if (prevSpace) continue;
            prevSpace = true;
        } else {
            prevSpace = false;
        }
        out.push_back(c);
    }
    return out;
}

std::string countLabel(int n, const char* singular, const char* pluralWord) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%d %s", n, n > 1 ? pluralWord : singular);
    return buf;
}

}  // namespace

// ================================================================== setup ==

bool App::init(std::string* error) {
    if (!platform::initStorage(error)) return false;
    if (!renderer_.init(error)) return false;
    platform::initInput();

    std::string nerr;
    if (!platform::initNetwork(&nerr)) {
        // The application still works offline; requests will report an error.
        toast_ = nerr.empty() ? "Réseau indisponible" : nerr;
        toastUntil_ = 4.0;
    }

    std::string cerr;
    if (!core::loadConfig(platform::dataDir(), config_, &cerr)) {
        toast_ = "Configuration illisible : valeurs par défaut utilisées.";
        toastUntil_ = 3.5;
    }
    renderer_.setTextScale(config_.text_scale);

    std::string herr;
    if (!core::loadConversations(platform::dataDir(), convs_, activeId_, &herr)) {
        toast_ = "Historique illisible : conversation vide.";
        toastUntil_ = 3.5;
    }
    if (!activeId_.empty() && !findConv(activeId_)) activeId_.clear();

    chatFocus_ = 0;
    needScrollBottom_ = true;
    time_ = 0.0;
    return true;
}

void App::shutdown() {
    http_.cancel();
    platform::shutdownNetwork();
    renderer_.shutdown();
    platform::shutdownStorage();
}

// ================================================================= helpers ==

core::Conversation* App::findConv(const std::string& id) {
    if (id.empty()) return nullptr;
    for (auto& c : convs_) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

core::Conversation* App::activeConv() {
    return findConv(activeId_);
}

core::Conversation& App::ensureConversation() {
    if (auto* c = activeConv()) return *c;
    core::Conversation c;
    c.id = core::makeConversationId(platform::nowMillis(), idBump_++);
    c.title = "Nouvelle conversation";
    c.created_at = c.updated_at = platform::nowSeconds();
    convs_.insert(convs_.begin(), std::move(c));
    while (convs_.size() > 100) convs_.pop_back();
    activeId_ = convs_.front().id;
    return convs_.front();
}

void App::saveConversations() {
    std::string err;
    if (!core::saveConversations(platform::dataDir(), convs_, activeId_, &err)) {
        showToast("Erreur d'enregistrement : " + err);
    }
}

void App::saveConfigNow() {
    std::string err;
    if (!core::saveConfig(platform::dataDir(), config_, &err)) {
        showToast("Erreur d'enregistrement : " + err);
    }
}

void App::showToast(const std::string& msg) {
    toast_ = msg;
    toastUntil_ = time_ + 2.6;
}

void App::invalidateLayout() {
    layoutKey_.clear();
}

bool App::stepRepeat(bool edge, bool held, RepeatState& r, float dt) {
    if (!held) {
        r.armed = false;
        r.timer = 0.0f;
        return edge;
    }
    if (edge) {
        r.armed = true;
        r.timer = 0.42f;
        return true;
    }
    if (!r.armed) {
        r.armed = true;
        r.timer = 0.42f;
        return false;
    }
    r.timer -= dt;
    if (r.timer <= 0.0f) {
        r.timer = 0.085f;
        return true;
    }
    return false;
}

// ================================================================ layout ===

double App::maxScroll() const {
    double v = static_cast<double>(layout_.totalHeight) - static_cast<double>(kViewH);
    return v > 0.0 ? v : 0.0;
}

void App::clampScroll() {
    double ms = maxScroll();
    scrollTarget_ = clampT(scrollTarget_, 0.0, ms);
    scrollY_ = clampT(scrollY_, 0.0, ms);
}

void App::ensureLayout() {
    std::string key = activeId_;
    key += "|";
    key += generating_ ? "1" : "0";
    key += "|";
    key += std::to_string(renderer_.textScale());
    key += "|";
    key += chatError_;
    const core::Conversation* c = activeConv();
    key += "|";
    key += std::to_string(c ? c->messages.size() : 0);
    if (c && !c->messages.empty()) {
        key += "|";
        key += std::to_string(c->messages.back().content.size());
        key += ":";
        key += std::to_string(c->messages.back().timestamp);
    }
    if (key != layoutKey_) {
        rebuildLayout();
        layoutKey_ = key;
    }
}

void App::rebuildLayout() {
    layout_ = ChatLayout{};
    const core::TextMetrics metrics = renderer_.textMetrics();
    int y = 18;

    auto pushEntry = [&](ChatEntry&& e) {
        e.y = y;
        y += e.h + 16;
        layout_.entries.push_back(std::move(e));
    };

    const core::Conversation* conv = activeConv();
    if (conv) {
        for (const auto& m : conv->messages) {
            const bool user = (m.role == core::Role::User);
            ChatEntry e;
            e.kind = user ? ChatEntry::Kind::User : ChatEntry::Kind::Assistant;
            const int maxTextW = user ? 640 : 820;
            e.lines = core::layoutMarkdown(m.content, maxTextW, metrics);
            if (e.lines.empty()) {
                core::TextLine ln;
                ln.runs.push_back(core::TextRun{"(", core::TextStyle::Regular});
                ln.runs.push_back(core::TextRun{"vide", core::TextStyle::Regular});
                ln.runs.push_back(core::TextRun{")", core::TextStyle::Regular});
                ln.lineHeight = static_cast<int>(metrics.bodyLine);
                e.lines.push_back(std::move(ln));
            }
            int linesH = 0;
            float maxLineW = 0.0f;
            for (const auto& ln : e.lines) {
                linesH += ln.spaceBefore + ln.lineHeight;
                float w = static_cast<float>(ln.indent);
                for (const auto& run : ln.runs) w += metrics.measure(run.style, run.text);
                if (w > maxLineW) maxLineW = w;
            }
            e.padX = 18;
            e.padY = 14;
            int bw = static_cast<int>(maxLineW) + 2 * e.padX;
            if (bw < 56) bw = 56;
            if (bw > maxTextW + 2 * e.padX) bw = maxTextW + 2 * e.padX;
            e.w = bw;
            e.h = linesH + 2 * e.padY;
            e.x = user ? (kContentRight - e.w) : (kContentLeft + 34 + 14);
            e.textX = e.x + e.padX;
            e.textW = maxTextW;
            pushEntry(std::move(e));
        }
    }

    if (generating_) {
        ChatEntry e;
        e.kind = ChatEntry::Kind::Pending;
        e.x = kContentLeft + 48;
        e.w = 96;
        e.h = 52;
        e.textW = 96;
        pushEntry(std::move(e));
    }

    if (!generating_ && !chatError_.empty()) {
        ChatEntry e;
        e.kind = ChatEntry::Kind::Error;
        const int maxTextW = 800;
        e.lines = core::layoutMarkdown(chatError_, maxTextW, metrics);
        if (e.lines.empty()) e.lines = core::layoutMarkdown("Erreur inconnue.", maxTextW, metrics);
        int linesH = 0;
        float maxLineW = 0.0f;
        for (const auto& ln : e.lines) {
            linesH += ln.spaceBefore + ln.lineHeight;
            float w = static_cast<float>(ln.indent);
            for (const auto& run : ln.runs) w += metrics.measure(run.style, run.text);
            if (w > maxLineW) maxLineW = w;
        }
        e.padX = 20;
        e.padY = 16;
        int bw = static_cast<int>(maxLineW) + 2 * e.padX;
        int btnW = renderer_.textWidth(ui::Font::SmallBold, "Réessayer (A)") + 40;
        if (bw < btnW + 2 * e.padX + 8) bw = btnW + 2 * e.padX + 8;
        if (bw < 380) bw = 380;
        if (bw > maxTextW + 2 * e.padX) bw = maxTextW + 2 * e.padX;
        e.w = bw;
        e.h = e.padY + linesH + 14 + 38 + e.padY;
        e.x = kContentLeft + 48;
        e.textX = e.x + e.padX;
        e.textW = maxTextW;
        pushEntry(std::move(e));
    }

    layout_.totalHeight = y + 12;
    if (needScrollBottom_) {
        scrollTarget_ = maxScroll();
        scrollY_ = scrollTarget_;
        needScrollBottom_ = false;
    } else {
        clampScroll();
    }
}

// ============================================================== networking ==

bool App::startRequest(const core::Conversation& conv) {
    std::string url = core::chatCompletionsUrl(config_.base_url);
    if (url.empty()) {
        chatError_ = "URL de base invalide. Ouvrez les paramètres (Y).";
        chatFocus_ = 2;
        invalidateLayout();
        return false;
    }
    if (core::trim(config_.api_key).empty()) {
        chatError_ = "Aucune clé API configurée. Appuyez sur Y pour ouvrir les paramètres.";
        chatFocus_ = 2;
        invalidateLayout();
        return false;
    }
    std::string body = core::buildChatRequestJson(config_, conv.messages);
    std::vector<std::string> headers;
    headers.push_back("Content-Type: application/json");
    headers.push_back("Accept: application/json");
    headers.push_back("Authorization: Bearer " + core::trim(config_.api_key));

    std::string err;
    if (!http_.start(url, headers, body, &err)) {
        chatError_ = err;
        chatFocus_ = 2;
        invalidateLayout();
        return false;
    }
    generating_ = true;
    pendingConvId_ = conv.id;
    chatError_.clear();
    needScrollBottom_ = true;
    invalidateLayout();
    return true;
}

void App::cancelGeneration(const std::string& errorMessage) {
    if (!generating_) return;
    http_.cancel();
    generating_ = false;
    std::string cid = pendingConvId_;
    pendingConvId_.clear();
    if (activeId_ == cid && !errorMessage.empty()) {
        chatError_ = errorMessage;
        chatFocus_ = 2;
    }
    invalidateLayout();
}

void App::handleHttpDone() {
    generating_ = false;
    std::string cid = pendingConvId_;
    pendingConvId_.clear();
    core::CompletionResult r = core::parseChatResponse(http_.httpStatus(), http_.body(), http_.error(), http_.ok());
    core::Conversation* c = findConv(cid);
    if (!c) {
        invalidateLayout();
        return;
    }
    if (r.ok) {
        core::Message m;
        m.role = core::Role::Assistant;
        m.content = r.content;
        m.timestamp = platform::nowSeconds();
        const double ms = maxScroll();
        const bool wasAtBottom = (scrollTarget_ >= ms - 40.0);
        c->messages.push_back(std::move(m));
        c->updated_at = platform::nowSeconds();
        saveConversations();
        if (activeId_ == cid) {
            if (wasAtBottom) needScrollBottom_ = true;
            chatError_.clear();
            chatFocus_ = 0;
            invalidateLayout();
        }
    } else {
        if (activeId_ == cid) {
            chatError_ = r.error;
            chatFocus_ = 2;
            invalidateLayout();
        } else {
            showToast("Erreur : " + core::truncateUtf8(r.error, 120));
        }
    }
}

void App::sendDraft() {
    std::string text = core::trim(draft_);
    if (text.empty()) {
        chatFocus_ = 0;
        return;
    }
    if (core::trim(config_.api_key).empty()) {
        chatError_ = "Aucune clé API configurée. Appuyez sur Y pour ouvrir les paramètres.";
        chatFocus_ = 2;
        invalidateLayout();
        return;
    }
    core::Conversation& c = ensureConversation();
    core::Message m;
    m.role = core::Role::User;
    m.content = text;
    m.timestamp = platform::nowSeconds();
    c.messages.push_back(std::move(m));
    if (c.title.empty() || c.title == "Nouvelle conversation") {
        c.title = core::makeTitle(text);
    }
    c.updated_at = m.timestamp;
    draft_.clear();
    chatError_.clear();
    chatFocus_ = 0;
    needScrollBottom_ = true;
    saveConversations();
    invalidateLayout();
    startRequest(c);
}

void App::newConversation() {
    if (generating_) cancelGeneration("");
    if (activeId_.empty() && draft_.empty() && chatError_.empty()) {
        showToast("Nouvelle conversation");
        return;
    }
    activeId_.clear();
    draft_.clear();
    chatError_.clear();
    chatFocus_ = 0;
    scrollY_ = 0.0;
    scrollTarget_ = 0.0;
    needScrollBottom_ = true;
    saveConversations();
    invalidateLayout();
    showToast("Nouvelle conversation");
}

void App::openHistory() {
    histOrder_.clear();
    std::vector<size_t> idx(convs_.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
    std::sort(idx.begin(), idx.end(), [&](size_t a, size_t b) {
        return convs_[a].updated_at > convs_[b].updated_at;
    });
    for (size_t i : idx) histOrder_.push_back(convs_[i].id);
    histSel_ = 0;
    for (size_t i = 0; i < histOrder_.size(); ++i) {
        if (histOrder_[i] == activeId_) {
            histSel_ = static_cast<int>(i);
            break;
        }
    }
    histScrollY_ = 0.0;
    histScrollTarget_ = 0.0;
    screen_ = Screen::History;
}

void App::activateSetting(int row) {
    std::string out;
    switch (row) {
        case 0: {
            if (platform::askKeyboard("Clé API", "Saisissez votre clé API. Laissez vide pour effacer.", config_.api_key, true, 500, out)) {
                config_.api_key = core::trim(out);
                saveConfigNow();
                showToast(config_.api_key.empty() ? "Clé API effacée" : "Clé API enregistrée");
            }
            break;
        }
        case 1: {
            if (platform::askKeyboard("URL de base", "Exemple : https://api.openai.com/v1", config_.base_url, false, 300, out)) {
                std::string u = core::trim(out);
                while (!u.empty() && u.back() == '/') u.pop_back();
                if (u.empty()) {
                    showToast("URL inchangée");
                } else if (!core::startsWith(u, "http://") && !core::startsWith(u, "https://")) {
                    showToast("URL invalide : http:// ou https:// requis");
                } else {
                    config_.base_url = u;
                    saveConfigNow();
                    showToast("URL enregistrée");
                }
            }
            break;
        }
        case 2: {
            if (platform::askKeyboard("Modèle", "Exemple : gpt-6.1-terra", config_.model, false, 100, out)) {
                std::string m = core::trim(out);
                if (!m.empty()) {
                    config_.model = m;
                    saveConfigNow();
                    showToast("Modèle : " + m);
                }
            }
            break;
        }
        case 3: {
            if (platform::askKeyboard("Prompt système", "Instructions données à l'IA (facultatif)", config_.system_prompt, false, 500, out)) {
                config_.system_prompt = core::trim(out);
                saveConfigNow();
                showToast("Prompt système enregistré");
            }
            break;
        }
        case 4: {
            config_.text_scale = (config_.text_scale == 100) ? 115 : 100;
            renderer_.setTextScale(config_.text_scale);
            saveConfigNow();
            invalidateLayout();
            showToast(config_.text_scale == 100 ? "Texte : normale" : "Texte : grand");
            break;
        }
        default:
            break;
    }
}

// ================================================================== input ==

void App::handleModal(const platform::InputFrame& in) {
    if (modal_ == Modal::Quit) {
        if (in.a) {
            running_ = false;
        } else if (in.b || in.plus) {
            modal_ = Modal::None;
        }
        return;
    }
    if (modal_ == Modal::DeleteConversation) {
        if (in.a) {
            std::string id = deleteId_;
            deleteId_.clear();
            modal_ = Modal::None;
            for (auto it = convs_.begin(); it != convs_.end(); ++it) {
                if (it->id == id) {
                    convs_.erase(it);
                    break;
                }
            }
            if (activeId_ == id) {
                activeId_.clear();
                chatError_.clear();
                chatFocus_ = 0;
                draft_.clear();
                invalidateLayout();
            }
            saveConversations();
            openHistory();
            if (!histOrder_.empty()) {
                histSel_ = clampT(histSel_, 0, static_cast<int>(histOrder_.size()) - 1);
            }
            showToast("Conversation supprimée");
        } else if (in.b) {
            modal_ = Modal::None;
            deleteId_.clear();
        }
    }
}

void App::handleChat(const platform::InputFrame& in, float dt) {
    const double ms = maxScroll();

    if (stepRepeat(in.zlDown, in.zlHeld, repZL_, dt)) {
        scrollTarget_ = clampT(scrollTarget_ - 380.0, 0.0, ms);
    }
    if (stepRepeat(in.zrDown, in.zrHeld, repZR_, dt)) {
        scrollTarget_ = clampT(scrollTarget_ + 380.0, 0.0, ms);
    }
    if (stepRepeat(in.up, in.holdUp, repUp_, dt)) {
        scrollTarget_ = clampT(scrollTarget_ - 120.0, 0.0, ms);
    }
    if (stepRepeat(in.down, in.holdDown, repDown_, dt)) {
        scrollTarget_ = clampT(scrollTarget_ + 120.0, 0.0, ms);
    }
    if (std::fabs(in.stickY) > 0.4f && std::fabs(in.stickY) > std::fabs(in.stickX)) {
        scrollTarget_ = clampT(scrollTarget_ - static_cast<double>(in.stickY) * 900.0 * dt, 0.0, ms);
    }

    if (in.left) {
        if (chatFocus_ == 1 || chatFocus_ == 2) chatFocus_ = 0;
    }
    if (in.right) {
        if (chatFocus_ == 0 || chatFocus_ == 2) chatFocus_ = 1;
    }

    if (in.y) {
        screen_ = Screen::Settings;
        setSel_ = 0;
        return;
    }
    if (in.minus) {
        openHistory();
        return;
    }
    if (in.x) {
        newConversation();
        return;
    }
    if (in.plus) {
        modal_ = Modal::Quit;
        return;
    }
    if (in.b) {
        if (generating_) {
            cancelGeneration("Génération interrompue.");
            return;
        }
        if (!chatError_.empty()) {
            chatError_.clear();
            chatFocus_ = 0;
            invalidateLayout();
            return;
        }
        modal_ = Modal::Quit;
        return;
    }
    if (in.a) {
        if (chatFocus_ == 0) {
            std::string out;
            if (platform::askKeyboard("ChatGPT", "Écrivez votre message puis validez.", draft_, false, 500, out)) {
                draft_ = out;
                chatFocus_ = core::trim(draft_).empty() ? 0 : 1;
            }
        } else if (chatFocus_ == 1) {
            if (generating_) {
                cancelGeneration("Génération interrompue.");
            } else {
                sendDraft();
            }
        } else if (chatFocus_ == 2) {
            if (!generating_) {
                core::Conversation* c = activeConv();
                chatError_.clear();
                if (c && !c->messages.empty()) {
                    if (startRequest(*c)) chatFocus_ = 0;
                } else {
                    chatFocus_ = 0;
                }
                invalidateLayout();
            }
        }
    }
}

void App::handleSettings(const platform::InputFrame& in, float dt) {
    const int kRows = 5;
    if (stepRepeat(in.up, in.holdUp, repUp_, dt)) {
        setSel_ = (setSel_ + kRows - 1) % kRows;
    }
    if (stepRepeat(in.down, in.holdDown, repDown_, dt)) {
        setSel_ = (setSel_ + 1) % kRows;
    }
    if (in.left || in.right) {
        if (setSel_ == 2) {
            const auto& presets = core::modelPresets();
            const int n = static_cast<int>(presets.size());
            int cur = -1;
            for (int i = 0; i < n; ++i) {
                if (presets[i] == config_.model) cur = i;
            }
            int next;
            if (cur < 0) next = in.right ? 0 : n - 1;
            else next = (cur + (in.right ? 1 : -1) + n) % n;
            config_.model = presets[next];
            saveConfigNow();
            showToast("Modèle : " + config_.model);
        } else if (setSel_ == 4) {
            config_.text_scale = (config_.text_scale == 100) ? 115 : 100;
            renderer_.setTextScale(config_.text_scale);
            saveConfigNow();
            invalidateLayout();
            showToast(config_.text_scale == 100 ? "Texte : normale" : "Texte : grand");
        }
    }
    if (in.a) activateSetting(setSel_);
    if (in.b || in.y) {
        screen_ = Screen::Chat;
        return;
    }
}

void App::handleHistory(const platform::InputFrame& in, float dt) {
    const int n = static_cast<int>(histOrder_.size());
    const double view = static_cast<double>(668 - 84);
    const double maxHist = static_cast<double>(n) * kRowH - view;
    const double maxScrollH = maxHist > 0.0 ? maxHist : 0.0;

    if (stepRepeat(in.zlDown, in.zlHeld, repZL_, dt)) {
        histScrollTarget_ = clampT(histScrollTarget_ - 360.0, 0.0, maxScrollH);
    }
    if (stepRepeat(in.zrDown, in.zrHeld, repZR_, dt)) {
        histScrollTarget_ = clampT(histScrollTarget_ + 360.0, 0.0, maxScrollH);
    }
    if (n > 0) {
        bool moved = false;
        if (stepRepeat(in.up, in.holdUp, repUp_, dt)) {
            histSel_ = (histSel_ + n - 1) % n;
            moved = true;
        }
        if (stepRepeat(in.down, in.holdDown, repDown_, dt)) {
            histSel_ = (histSel_ + 1) % n;
            moved = true;
        }
        if (moved) {
            const double top = histSel_ * kRowH;
            const double bottom = top + kCardH;
            if (top < histScrollTarget_) histScrollTarget_ = top;
            if (bottom > histScrollTarget_ + view) histScrollTarget_ = bottom - view;
            histScrollTarget_ = clampT(histScrollTarget_, 0.0, maxScrollH);
        }
    }

    if (in.b) {
        screen_ = Screen::Chat;
        return;
    }
    if (in.x) {
        if (generating_) {
            showToast("Arrêtez d'abord la réponse en cours (B).");
            return;
        }
        if (n > 0) {
            modal_ = Modal::DeleteConversation;
            deleteId_ = histOrder_[histSel_];
        }
        return;
    }
    if (in.a) {
        if (n == 0) return;
        if (generating_) {
            showToast("Attendez la fin de la réponse (B pour arrêter).");
            return;
        }
        activeId_ = histOrder_[histSel_];
        draft_.clear();
        chatError_.clear();
        chatFocus_ = 0;
        needScrollBottom_ = true;
        saveConversations();
        invalidateLayout();
        screen_ = Screen::Chat;
    }
}

void App::updateScroll(float dt) {
    const double ms = maxScroll();
    scrollTarget_ = clampT(scrollTarget_, 0.0, ms);
    double diff = scrollTarget_ - scrollY_;
    if (std::fabs(diff) < 0.5) {
        scrollY_ = scrollTarget_;
    } else {
        scrollY_ += diff * std::min(1.0, static_cast<double>(dt) * 18.0);
    }

    const double view = static_cast<double>(668 - 84);
    double maxH = static_cast<double>(histOrder_.size()) * kRowH - view;
    if (maxH < 0.0) maxH = 0.0;
    histScrollTarget_ = clampT(histScrollTarget_, 0.0, maxH);
    double hdiff = histScrollTarget_ - histScrollY_;
    if (std::fabs(hdiff) < 0.5) {
        histScrollY_ = histScrollTarget_;
    } else {
        histScrollY_ += hdiff * std::min(1.0, static_cast<double>(dt) * 18.0);
    }
}

// ================================================================== frame ==

void App::step(const platform::InputFrame& in, float dt) {
    if (!(dt > 0.0f)) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;
    time_ += dt;

    if (in.quitRequested || in.appletShouldExit) running_ = false;

    if (generating_) {
        http_.poll();
        if (http_.finished()) handleHttpDone();
    }

    if (modal_ != Modal::None) {
        handleModal(in);
    } else if (running_) {
        switch (screen_) {
            case Screen::Chat: handleChat(in, dt); break;
            case Screen::Settings: handleSettings(in, dt); break;
            case Screen::History: handleHistory(in, dt); break;
        }
    }

    ensureLayout();
    clampScroll();
    updateScroll(dt);

    switch (screen_) {
        case Screen::Chat: renderChat(); break;
        case Screen::Settings: renderSettings(); break;
        case Screen::History: renderHistory(); break;
    }
    if (modal_ != Modal::None) renderModal();
    renderToast();
    renderer_.present();
}

// ================================================================ drawing ==

int App::drawKeyHint(int x, int y, const std::string& key, const std::string& label, bool rightAligned) {
    const int badgeH = 26;
    int keyW = std::max(28, renderer_.textWidth(ui::Font::SmallBold, key) + 16);
    int labelW = renderer_.textWidth(ui::Font::Small, label);
    int total = keyW + 7 + labelW;
    int startX = rightAligned ? (x - total) : x;

    renderer_.roundedRect(startX, y, keyW, badgeH, 8, rgba(40, 42, 48));
    renderer_.roundedRectOutline(startX, y, keyW, badgeH, 8, rgba(255, 255, 255, 26), 1);
    int kh = renderer_.fontHeight(ui::Font::SmallBold);
    renderer_.drawTextCentered(ui::Font::SmallBold, key, startX + keyW / 2, y + (badgeH - kh) / 2 - 1, rgba(230, 232, 236));

    int lh = renderer_.fontHeight(ui::Font::Small);
    renderer_.drawText(ui::Font::Small, label, startX + keyW + 7, y + (badgeH - lh) / 2, kMuted);
    return startX;
}

void App::drawTopBar(const std::string& title, const std::vector<std::pair<std::string, std::string>>& hints) {
    renderer_.fillRect(0, 0, kWidth, kTopH, rgba(15, 15, 16, 248));
    renderer_.fillRect(0, kTopH - 1, kWidth, 1, kBorder);

    int x = kWidth - 24;
    for (auto it = hints.rbegin(); it != hints.rend(); ++it) {
        x = drawKeyHint(x, 19, it->first, it->second, true);
        x -= 18;
    }

    renderer_.circle(38, 32, 17, kAccent);
    drawSpark(renderer_, 38.0f, 32.0f, 10.0f, kText);
    int titleFontH = renderer_.fontHeight(ui::Font::Title);
    renderer_.drawText(ui::Font::Title, "ChatGPT", 64, (kTopH - titleFontH) / 2, kText);

    if (!title.empty()) {
        int brandW = renderer_.textWidth(ui::Font::Title, "ChatGPT");
        int sepX = 64 + brandW + 16;
        renderer_.fillRect(sepX, 20, 1, kTopH - 40, rgba(255, 255, 255, 34));
        int textX = sepX + 16;
        int maxW = x - textX - 8;
        std::string fitted = fitText(renderer_, ui::Font::Small, title, maxW);
        int sh = renderer_.fontHeight(ui::Font::Small);
        renderer_.drawText(ui::Font::Small, fitted, textX, (kTopH - sh) / 2, kMuted);
    }
}

void App::drawMessageLines(const ChatEntry& e, int textLeft, int top, int maxTextW, ui::Color base, ui::Color quoteColor) {
    const auto& lines = e.lines;
    if (lines.empty()) return;

    std::vector<int> lineY(lines.size());
    int cy = top;
    for (size_t i = 0; i < lines.size(); ++i) {
        cy += lines[i].spaceBefore;
        lineY[i] = cy;
        cy += lines[i].lineHeight;
    }

    // Fenced code blocks: one rounded background per block, sized to the
    // widest line of the block (never wider than the text column).
    for (size_t i = 0; i < lines.size();) {
        if (lines[i].code && lines[i].codeFirst) {
            size_t j = i;
            while (j + 1 < lines.size() && lines[j + 1].code) ++j;
            float blockW = 0.0f;
            for (size_t k = i; k <= j; ++k) {
                float w = static_cast<float>(lines[k].indent);
                for (const auto& r : lines[k].runs) w += renderer_.measureStyle(r.style, r.text);
                if (w > blockW) blockW = w;
            }
            int bgW = static_cast<int>(blockW) + 24;
            if (bgW > maxTextW + 24) bgW = maxTextW + 24;
            if (bgW < 48) bgW = 48;
            int y0 = lineY[i] - 8;
            int y1 = lineY[j] + lines[j].lineHeight + 8;
            renderer_.roundedRect(textLeft - 12, y0, bgW, y1 - y0, 10, kCodeBg);
            i = j + 1;
        } else {
            ++i;
        }
    }

    for (size_t i = 0; i < lines.size(); ++i) {
        const auto& ln = lines[i];
        const int y = lineY[i];
        if (ln.divider) {
            renderer_.fillRect(textLeft, y + 8, maxTextW, 1, kBorder);
            continue;
        }
        if (ln.quote) {
            renderer_.fillRect(textLeft + ln.indent - 10, y + 1, 3, ln.lineHeight - 2, kQuoteBar);
        }
        int x = textLeft + ln.indent;
        int baseAsc = 0;
        for (const auto& r : ln.runs) {
            int a = renderer_.styleAscent(r.style);
            if (a > baseAsc) baseAsc = a;
        }
        for (const auto& r : ln.runs) {
            if (r.text.empty()) continue;
            Color col = base;
            if (ln.quote) col = quoteColor;
            if (r.style == core::TextStyle::Code) {
                col = ln.code ? rgba(232, 234, 238) : kInlineCode;
            }
            int w = static_cast<int>(renderer_.measureStyle(r.style, r.text));
            int ry = y + baseAsc - renderer_.styleAscent(r.style);
            if (r.style == core::TextStyle::Code && !ln.code) {
                renderer_.roundedRect(x - 4, y + 2, w + 8, ln.lineHeight - 4, 6, kInlineCodeBg);
            }
            renderer_.drawRun(r.style, r.text, x, ry, col);
            x += w;
        }
    }
}

void App::drawEntry(const ChatEntry& e, int topY, double scroll) {
    const int ey = topY + e.y - static_cast<int>(std::lround(scroll));

    if (e.kind == ChatEntry::Kind::User) {
        renderer_.roundedRect(e.x, ey, e.w, e.h, 20, kUserBubble);
        drawMessageLines(e, e.x + e.padX, ey + e.padY, e.textW, kText, kMuted);
        return;
    }
    if (e.kind == ChatEntry::Kind::Assistant) {
        renderer_.circle(kAvatarCx, ey + 17, 17, rgba(37, 39, 44));
        drawSpark(renderer_, static_cast<float>(kAvatarCx), static_cast<float>(ey + 17), 9.5f, rgba(230, 232, 236));
        renderer_.roundedRect(e.x, ey, e.w, e.h, 20, kAssistantBubble);
        drawMessageLines(e, e.x + e.padX, ey + e.padY, e.textW, kAssistantText, kMuted);
        return;
    }
    if (e.kind == ChatEntry::Kind::Pending) {
        renderer_.circle(kAvatarCx, ey + 17, 17, rgba(37, 39, 44));
        drawSpark(renderer_, static_cast<float>(kAvatarCx), static_cast<float>(ey + 17), 9.5f, rgba(230, 232, 236));
        renderer_.roundedRect(e.x, ey, e.w, e.h, 20, kAssistantBubble);
        for (int i = 0; i < 3; ++i) {
            float phase = static_cast<float>(time_) * 5.0f - i * 0.7f;
            int dy = static_cast<int>(std::sin(phase) * 4.0f);
            int alpha = static_cast<int>(150 + 70 * (0.5f + 0.5f * std::sin(phase)));
            renderer_.circle(e.x + 28 + i * 20, ey + 26 + dy, 5, rgba(172, 178, 188, alpha));
        }
        return;
    }
    // Error notice.
    renderer_.roundedRect(e.x, ey, e.w, e.h, 18, kErrorBg);
    renderer_.roundedRectOutline(e.x, ey, e.w, e.h, 18, kErrorBorder, 2);
    drawMessageLines(e, e.x + e.padX, ey + e.padY, e.textW, kErrorText, kErrorText);

    const std::string label = "Réessayer (A)";
    int btnW = renderer_.textWidth(ui::Font::SmallBold, label) + 40;
    int btnH = 38;
    int btnX = e.x + e.padX;
    int btnY = ey + e.h - e.padY - btnH;
    bool focused = (chatFocus_ == 2);
    renderer_.roundedRect(btnX, btnY, btnW, btnH, 12, focused ? kAccent : rgba(60, 38, 42));
    if (!focused) renderer_.roundedRectOutline(btnX, btnY, btnW, btnH, 12, rgba(140, 70, 78), 1);
    int lh = renderer_.fontHeight(ui::Font::SmallBold);
    renderer_.drawTextCentered(ui::Font::SmallBold, label, btnX + btnW / 2, btnY + (btnH - lh) / 2, kText);
}

void App::renderChat() {
    renderer_.clear(kBg);

    renderer_.setClip(0, kTopH, kWidth, kViewH);
    for (const auto& e : layout_.entries) {
        const int ey = kTopH + e.y - static_cast<int>(std::lround(scrollY_));
        if (ey + e.h < kTopH - 30 || ey > kTopH + kViewH + 30) continue;
        drawEntry(e, kTopH, scrollY_);
    }
    renderer_.clearClip();

    if (layout_.entries.empty()) {
        const int cx = kWidth / 2;
        renderer_.circle(cx, 264, 38, kAccent);
        drawSpark(renderer_, static_cast<float>(cx), 264.0f, 22.0f, kText);
        renderer_.drawTextCentered(ui::Font::H2, "Comment puis-je vous aider ?", cx, 326, kText);
        renderer_.drawTextCentered(ui::Font::Small, "Appuyez sur A pour écrire un message.", cx, 374, kMuted);
        if (core::trim(config_.api_key).empty()) {
            const int cardW = 560, cardH = 86;
            const int cardX = cx - cardW / 2, cardY = 424;
            renderer_.roundedRect(cardX, cardY, cardW, cardH, 16, rgba(43, 33, 20));
            renderer_.roundedRectOutline(cardX, cardY, cardW, cardH, 16, rgba(138, 90, 31), 2);
            renderer_.drawTextCentered(ui::Font::BodyBold, "Aucune clé API configurée", cx, cardY + 16, rgba(255, 208, 138));
            renderer_.drawTextCentered(ui::Font::Small, "Appuyez sur Y pour ouvrir les paramètres.", cx, cardY + 50, rgba(214, 196, 170));
        }
    }

    // Scroll bar.
    const double ms = maxScroll();
    if (ms > 1.0) {
        const int trackX = kWidth - 12;
        const int trackY = kTopH + 8;
        const int trackH = kViewH - 16;
        renderer_.roundedRect(trackX, trackY, 4, trackH, 2, rgba(255, 255, 255, 12));
        int thumbH = static_cast<int>(trackH * (static_cast<double>(kViewH) / layout_.totalHeight));
        if (thumbH < 36) thumbH = 36;
        if (thumbH > trackH) thumbH = trackH;
        int thumbY = trackY + static_cast<int>((trackH - thumbH) * (scrollY_ / ms));
        renderer_.roundedRect(trackX, thumbY, 4, thumbH, 2, rgba(255, 255, 255, 70));
    }

    // Top bar.
    std::string title;
    if (const auto* c = activeConv()) title = c->title;
    drawTopBar(title, {{"−", "Historique"}, {"Y", "Paramètres"}, {"X", "Nouvelle"}});

    // Input bar.
    const int barX = 20, barY = 622, barW = 1240, barH = 56, barR = 28;
    const int barCy = barY + barH / 2;
    renderer_.roundedRect(barX, barY, barW, barH, barR, rgba(27, 28, 32));
    if (chatFocus_ == 0) {
        renderer_.roundedRectOutline(barX, barY, barW, barH, barR, kAccent, 2);
    }
    const int btnR = 22;
    const int btnCx = barX + barW - 10 - btnR;
    const int textLeft = barX + 26;
    const int textMaxW = (btnCx - btnR - 16) - textLeft;
    const int bodyH = renderer_.fontHeight(ui::Font::Body);
    std::string shown;
    Color textColor;
    if (draft_.empty()) {
        shown = "Écrivez un message…";
        textColor = rgba(122, 126, 134);
    } else {
        shown = tailToWidth(renderer_, ui::Font::Body, draft_, textMaxW);
        textColor = kText;
    }
    renderer_.drawText(ui::Font::Body, shown, textLeft, barCy - bodyH / 2 - 1, textColor);

    const bool canSend = !core::trim(draft_).empty();
    Color btnBg;
    if (generating_) btnBg = rgba(58, 32, 37);
    else if (canSend) btnBg = kAccent;
    else btnBg = rgba(38, 52, 48);
    renderer_.circle(btnCx, barCy, btnR, btnBg);
    if (generating_) {
        renderer_.roundedRect(btnCx - 7, barCy - 7, 14, 14, 3, kText);
    } else {
        Color ic = canSend ? kText : rgba(150, 170, 162);
        renderer_.fillTriangle(static_cast<float>(btnCx), static_cast<float>(barCy - 11),
                               static_cast<float>(btnCx - 9), static_cast<float>(barCy + 1),
                               static_cast<float>(btnCx + 9), static_cast<float>(barCy + 1), ic);
        renderer_.fillRect(btnCx - 2, barCy, 4, 12, ic);
    }
    if (chatFocus_ == 1) {
        renderer_.roundedRectOutline(btnCx - btnR - 4, barCy - btnR - 4, 2 * btnR + 8, 2 * btnR + 8, btnR + 4, kAccent, 2);
    }

    std::string hintsLine;
    if (generating_) {
        hintsLine = "A Écrire  •  B Arrêter la réponse  •  ZL/ZR Défiler";
    } else if (!chatError_.empty() && chatFocus_ == 2) {
        hintsLine = "A Réessayer  •  B Fermer  •  X Nouvelle conversation  •  Y Paramètres";
    } else {
        hintsLine = "A Valider  •  X Nouvelle conversation  •  Y Paramètres  •  − Historique  •  ZL/ZR Défiler";
    }
    renderer_.drawTextCentered(ui::Font::Small, hintsLine, kWidth / 2, 688, kFaint);
}

void App::renderSettings() {
    renderer_.clear(kBg);
    drawTopBar("Paramètres", {{"B", "Retour"}});

    const int x = 60, w = 1160, rowH = 78, gap = 10;
    int y = 86;
    const char* labels[5] = {"CLÉ API", "URL DE BASE", "MODÈLE", "PROMPT SYSTÈME", "TAILLE DU TEXTE"};
    for (int i = 0; i < 5; ++i) {
        const bool sel = (i == setSel_);
        renderer_.roundedRect(x, y, w, rowH, 16, sel ? kCardSel : kCard);
        if (sel) renderer_.roundedRectOutline(x, y, w, rowH, 16, kAccent, 2);
        renderer_.drawText(ui::Font::SmallBold, labels[i], x + 24, y + 12, sel ? kAccent : rgba(146, 150, 158));

        std::string value;
        std::string hint = "Modifier";
        bool muted = false;
        switch (i) {
            case 0:
                value = core::maskSecret(config_.api_key);
                muted = config_.api_key.empty();
                hint = "Modifier";
                break;
            case 1:
                value = config_.base_url;
                break;
            case 2:
                value = config_.model;
                hint = "Modifier  ◀ ▶";
                break;
            case 3:
                value = config_.system_prompt.empty() ? "(aucun)" : singleLine(config_.system_prompt);
                muted = config_.system_prompt.empty();
                break;
            case 4:
                value = config_.text_scale == 100 ? "Normale (100 %)" : "Grande (115 %)";
                hint = "Basculer";
                break;
            default:
                break;
        }
        int hintW = renderer_.textWidth(ui::Font::Small, hint);
        int hintX = x + w - 24 - hintW;
        int valueMaxW = hintX - (x + 24) - 20;
        renderer_.drawText(ui::Font::Body, fitText(renderer_, ui::Font::Body, value, valueMaxW), x + 24, y + 38,
                           muted ? kFaint : kText);
        renderer_.drawText(ui::Font::Small, hint, hintX, y + 32, kFaint);
        y += rowH + gap;
    }

    const int cardY = y + 4;
    renderer_.roundedRect(x, cardY, w, 86, 16, rgba(20, 21, 24));
    renderer_.drawText(ui::Font::SmallBold, "Stockage local et confidentialité", x + 24, cardY + 14, rgba(160, 165, 174));
    renderer_.drawText(ui::Font::Small,
                       "La configuration est enregistrée sur la carte SD : sdmc:/switch/nxChatGPT/config.json.",
                       x + 24, cardY + 38, kMuted);
    renderer_.drawText(ui::Font::Small,
                       "La clé API n'est intégrée ni au code ni à l'application : elle reste sur la console.",
                       x + 24, cardY + 58, kMuted);

    renderer_.drawTextCentered(ui::Font::Small, "A Valider  •  B Retour", kWidth / 2, 688, kFaint);
}

void App::renderHistory() {
    renderer_.clear(kBg);
    drawTopBar("Conversations", {{"B", "Retour"}, {"X", "Supprimer"}, {"A", "Ouvrir"}});

    const int n = static_cast<int>(histOrder_.size());
    const int x = 60, w = 1160;
    const int listTop = 84, listBottom = 668;
    renderer_.setClip(0, listTop - 6, kWidth, listBottom - listTop + 12);
    for (int i = 0; i < n; ++i) {
        const int y = listTop + i * kRowH - static_cast<int>(std::lround(histScrollY_));
        if (y + kCardH < listTop - 10 || y > listBottom + 10) continue;
        const core::Conversation* c = findConv(histOrder_[i]);
        if (!c) continue;
        const bool sel = (i == histSel_);
        const bool cur = (c->id == activeId_);
        renderer_.roundedRect(x, y, w, kCardH, 16, sel ? kCardSel : kCard);
        if (sel) renderer_.roundedRectOutline(x, y, w, kCardH, 16, kAccent, 2);
        if (cur) renderer_.circle(x + 26, y + kCardH / 2, 5, kAccent);
        const int textX = x + (cur ? 46 : 26);
        const int maxW = x + w - 26 - textX;
        std::string title = fitText(renderer_, ui::Font::BodyBold, c->title, maxW);
        renderer_.drawText(ui::Font::BodyBold, title, textX, y + 10, kText);
        std::string sub = countLabel(static_cast<int>(c->messages.size()), "message", "messages");
        if (c->updated_at > 0) sub += "  •  " + core::formatLocalTime(c->updated_at, "%d/%m/%Y %H:%M");
        if (generating_ && c->id == pendingConvId_) sub += "  •  réponse en cours…";
        renderer_.drawText(ui::Font::Small, fitText(renderer_, ui::Font::Small, sub, maxW), textX, y + 44, kMuted);
    }
    renderer_.clearClip();

    if (n == 0) {
        renderer_.drawTextCentered(ui::Font::BodyBold, "Aucune conversation enregistrée", kWidth / 2, 306, kMuted);
        renderer_.drawTextCentered(ui::Font::Small, "Écrivez un message pour commencer.", kWidth / 2, 342, kFaint);
    }

    renderer_.drawTextCentered(ui::Font::Small,
                               n > 0 ? "A Ouvrir  •  X Supprimer  •  B Retour" : "X Nouvelle conversation  •  B Retour",
                               kWidth / 2, 688, kFaint);
}

void App::renderModal() {
    renderer_.shadeRect(0, 0, kWidth, kHeight, 170);
    const int cardW = 560, cardH = 220;
    const int cardX = (kWidth - cardW) / 2, cardY = (kHeight - cardH) / 2;
    renderer_.roundedRect(cardX, cardY, cardW, cardH, 22, rgba(29, 31, 35));
    renderer_.roundedRectOutline(cardX, cardY, cardW, cardH, 22, kBorder, 1);

    const int bW = 200, bH = 46, by = cardY + 138;
    const int ax = kWidth / 2 - bW - 12, bx = kWidth / 2 + 12;
    const int lh = renderer_.fontHeight(ui::Font::SmallBold);

    if (modal_ == Modal::Quit) {
        renderer_.drawTextCentered(ui::Font::H2, "Quitter ChatGPT ?", kWidth / 2, cardY + 34, kText);
        renderer_.drawTextCentered(ui::Font::Small, "Votre conversation est enregistrée sur la carte SD.", kWidth / 2,
                                   cardY + 82, kMuted);
        renderer_.roundedRect(ax, by, bW, bH, 14, kAccent);
        renderer_.drawTextCentered(ui::Font::SmallBold, "A  Quitter", ax + bW / 2, by + (bH - lh) / 2, kText);
        renderer_.roundedRect(bx, by, bW, bH, 14, rgba(46, 48, 54));
        renderer_.drawTextCentered(ui::Font::SmallBold, "B  Annuler", bx + bW / 2, by + (bH - lh) / 2, kText);
    } else {
        renderer_.drawTextCentered(ui::Font::H2, "Supprimer cette conversation ?", kWidth / 2, cardY + 34, kText);
        std::string title = "Conversation introuvable";
        for (const auto& c : convs_) {
            if (c.id == deleteId_) {
                title = c.title;
                break;
            }
        }
        title = fitText(renderer_, ui::Font::Small, title, cardW - 80);
        renderer_.drawTextCentered(ui::Font::Small, title, kWidth / 2, cardY + 82, kMuted);
        renderer_.roundedRect(ax, by, bW, bH, 14, kDanger);
        renderer_.drawTextCentered(ui::Font::SmallBold, "A  Supprimer", ax + bW / 2, by + (bH - lh) / 2, kText);
        renderer_.roundedRect(bx, by, bW, bH, 14, rgba(46, 48, 54));
        renderer_.drawTextCentered(ui::Font::SmallBold, "B  Annuler", bx + bW / 2, by + (bH - lh) / 2, kText);
    }
}

void App::renderToast() {
    if (toast_.empty() || time_ >= toastUntil_) return;
    int tw = renderer_.textWidth(ui::Font::SmallBold, toast_);
    int w = tw + 40, h = 38;
    int x = (kWidth - w) / 2, y = 74;
    renderer_.roundedRect(x, y, w, h, 19, rgba(38, 40, 46, 245));
    renderer_.roundedRectOutline(x, y, w, h, 19, rgba(255, 255, 255, 34), 1);
    int fh = renderer_.fontHeight(ui::Font::SmallBold);
    renderer_.drawText(ui::Font::SmallBold, toast_, x + 20, y + (h - fh) / 2, kText);
}
