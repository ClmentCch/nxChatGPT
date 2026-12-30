#include "app.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

using ui::Color;
using ui::rgba;

constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr int kTopH = 64;
constexpr const char* kVersion = "1.0.1";
constexpr const char* kSiteUrl = "https://chatgpt.com/";

const Color kBg = rgba(15, 15, 16);
const Color kText = rgba(255, 255, 255);
const Color kMuted = rgba(142, 146, 154);
const Color kAccent = rgba(16, 163, 127);
const Color kCard = rgba(25, 26, 29);
const Color kBorder = rgba(255, 255, 255, 24);
const Color kOkText = rgba(160, 230, 200);
const Color kErrorBg = rgba(43, 28, 31);
const Color kErrorBorder = rgba(140, 58, 66);
const Color kErrorText = rgba(255, 198, 198);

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

// Découpe un texte en lignes qui tiennent dans maxW (coupure aux espaces).
std::vector<std::string> wrapLines(ui::Renderer& r, ui::Font f, const std::string& text, int maxW) {
    std::vector<std::string> lines;
    std::string cur;
    size_t i = 0;
    while (i < text.size()) {
        size_t start = i;
        while (i < text.size() && text[i] != ' ') ++i;
        std::string word = text.substr(start, i - start);
        std::string cand = cur.empty() ? word : cur + " " + word;
        if (!cur.empty() && r.textWidth(f, cand) > maxW) {
            lines.push_back(cur);
            cur = word;
        } else {
            cur = cand;
        }
        while (i < text.size() && text[i] == ' ') ++i;
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

int drawKeyHint(ui::Renderer& r, int x, int y, const std::string& key, const std::string& label, bool rightAligned) {
    const int badgeH = 26;
    int keyW = std::max(28, r.textWidth(ui::Font::SmallBold, key) + 16);
    int labelW = r.textWidth(ui::Font::Small, label);
    int total = keyW + 7 + labelW;
    int startX = rightAligned ? (x - total) : x;

    r.roundedRect(startX, y, keyW, badgeH, 8, rgba(40, 42, 48));
    r.roundedRectOutline(startX, y, keyW, badgeH, 8, rgba(255, 255, 255, 26), 1);
    int kh = r.fontHeight(ui::Font::SmallBold);
    r.drawTextCentered(ui::Font::SmallBold, key, startX + keyW / 2, y + (badgeH - kh) / 2 - 1, rgba(230, 232, 236));

    int lh = r.fontHeight(ui::Font::Small);
    r.drawText(ui::Font::Small, label, startX + keyW + 7, y + (badgeH - lh) / 2, kMuted);
    return startX;
}

}  // namespace

// ================================================================== setup ==

bool App::init(std::string* error) {
    if (!platform::initStorage(error)) return false;
    if (!renderer_.init(error)) return false;
    platform::initInput();
    time_ = 0.0;
    return true;
}

void App::shutdown() {
    renderer_.shutdown();
    platform::shutdownStorage();
}

// ================================================================== action ==

void App::openSite() {
    status_.clear();
    error_.clear();
    std::string err;
    bool ok = platform::openWebPage(kSiteUrl, &err);
    if (!ok) {
        error_ = err.empty() ? "Impossible d'ouvrir le navigateur de la Switch." : err;
    } else {
        status_ = "Navigateur fermé. Appuie sur A pour rouvrir ChatGPT.";
    }
}

// ================================================================== frame ==

void App::step(const platform::InputFrame& in, float dt) {
    if (!(dt > 0.0f)) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;
    time_ += dt;

    if (in.quitRequested || in.appletShouldExit) running_ = false;

    if (running_) {
        if (in.a) openSite();
        if (in.b || in.plus) running_ = false;
    }

    renderHome();
    renderer_.present();

    // Ouvre le site une seule fois, au lancement de l'application.
    if (running_ && !autoOpened_) {
        autoOpened_ = true;
        openSite();
    }
}

// ================================================================ drawing ==

void App::renderHome() {
    renderer_.clear(kBg);

    // Barre du haut.
    renderer_.fillRect(0, 0, kWidth, kTopH, rgba(15, 15, 16, 248));
    renderer_.fillRect(0, kTopH - 1, kWidth, 1, kBorder);
    renderer_.circle(38, 32, 17, kAccent);
    drawSpark(renderer_, 38.0f, 32.0f, 10.0f, kText);
    int titleH = renderer_.fontHeight(ui::Font::Title);
    renderer_.drawText(ui::Font::Title, "ChatGPT", 64, (kTopH - titleH) / 2, kText);
    int brandW = renderer_.textWidth(ui::Font::Title, "ChatGPT");
    std::string ver = std::string("version ") + kVersion;
    int verH = renderer_.fontHeight(ui::Font::Small);
    renderer_.drawText(ui::Font::Small, ver, 64 + brandW + 14, (kTopH - verH) / 2 + 3, kMuted);
    drawKeyHint(renderer_, kWidth - 24, 19, "B / +", "Quitter", true);

    // Logo, titre et sous-titre.
    renderer_.circle(kWidth / 2, 166, 56, kAccent);
    drawSpark(renderer_, static_cast<float>(kWidth / 2), 166.0f, 31.0f, kText);
    renderer_.drawTextCentered(ui::Font::H1, "ChatGPT", kWidth / 2, 240, kText);
    renderer_.drawTextCentered(ui::Font::H2, "Le site de chat, sans clé API", kWidth / 2, 286, kMuted);

    // Carte d'explication.
    const int cardX = 250, cardY = 340, cardW = 780;
    const int lineH = renderer_.fontHeight(ui::Font::Body);
    const int lineGap = 7;
    const std::string desc =
        "ChatGPT s'ouvre dans le navigateur intégré de la Nintendo Switch. "
        "Une connexion Internet est nécessaire. Connecte-toi avec ton compte "
        "ChatGPT, comme sur le site chatgpt.com.";
    std::vector<std::string> lines = wrapLines(renderer_, ui::Font::Body, desc, cardW - 60);
    int cardH = 28 + static_cast<int>(lines.size()) * (lineH + lineGap) - lineGap + 28;
    renderer_.roundedRect(cardX, cardY, cardW, cardH, 20, kCard);
    renderer_.roundedRectOutline(cardX, cardY, cardW, cardH, 20, kBorder, 1);
    int ty = cardY + 28;
    for (const auto& l : lines) {
        renderer_.drawTextCentered(ui::Font::Body, l, kWidth / 2, ty, kText);
        ty += lineH + lineGap;
    }

    // Bouton principal : A  Ouvrir ChatGPT.
    const int bw = 470, bh = 70;
    const int bx = (kWidth - bw) / 2;
    const int by = cardY + cardH + 28;
    renderer_.roundedRect(bx, by, bw, bh, 18, kAccent);
    renderer_.roundedRectOutline(bx, by, bw, bh, 18, rgba(255, 255, 255, 45), 1);
    const std::string label = "Ouvrir ChatGPT";
    const int badge = 38;
    const int badgeGap = 16;
    int lw = renderer_.textWidth(ui::Font::H2, label);
    int total = badge + badgeGap + lw;
    int sx = bx + (bw - total) / 2;
    renderer_.roundedRect(sx, by + (bh - badge) / 2, badge, badge, 11, rgba(255, 255, 255, 240));
    int kh = renderer_.fontHeight(ui::Font::BodyBold);
    renderer_.drawTextCentered(ui::Font::BodyBold, "A", sx + badge / 2, by + (bh - kh) / 2 - 1, rgba(10, 96, 76));
    int lh = renderer_.fontHeight(ui::Font::H2);
    renderer_.drawText(ui::Font::H2, label, sx + badge + badgeGap, by + (bh - lh) / 2, kText);

    // Message d'état ou d'erreur sous le bouton.
    const int msgY = by + bh + 18;
    if (!error_.empty()) {
        std::vector<std::string> el = wrapLines(renderer_, ui::Font::Body, error_, 820);
        int eh = 16 + static_cast<int>(el.size()) * (lineH + 5) - 5 + 16;
        const int ex = 230, ew = 820;
        renderer_.roundedRect(ex, msgY, ew, eh, 14, kErrorBg);
        renderer_.roundedRectOutline(ex, msgY, ew, eh, 14, kErrorBorder, 1);
        int ey = msgY + 16;
        for (const auto& l : el) {
            renderer_.drawTextCentered(ui::Font::Body, l, kWidth / 2, ey, kErrorText);
            ey += lineH + 5;
        }
    } else if (!status_.empty()) {
        renderer_.drawTextCentered(ui::Font::Body, status_, kWidth / 2, msgY, kOkText);
    }
}
