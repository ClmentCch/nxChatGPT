// SDL2 drawing helpers for nxChatGPT: antialiased rounded rectangles,
// primitives and a bounded LRU cache of text textures.
#pragma once

#include <SDL.h>
#include <SDL_ttf.h>

#include <list>
#include <string>
#include <unordered_map>

#include "core/core.hpp"

namespace ui {

struct Color {
    Uint8 r = 255, g = 255, b = 255, a = 255;
};

constexpr Color rgba(int r, int g, int b, int a = 255) {
    return Color{static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b), static_cast<Uint8>(a)};
}

enum class Font : int {
    Body = 0,
    BodyBold,
    BodyItalic,
    Mono,
    H1,
    H2,
    H3,
    Small,
    SmallBold,
    Title,
    Count
};

class Renderer {
public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool init(std::string* error);
    void shutdown();
    void setTextScale(int percent);
    int textScale() const { return scale_; }
    bool ready() const { return renderer_ != nullptr; }

    void clear(Color c);
    void present();
    void setClip(int x, int y, int w, int h);
    void clearClip();

    void fillRect(int x, int y, int w, int h, Color c);
    void fillTriangle(float x1, float y1, float x2, float y2, float x3, float y3, Color c);
    void roundedRect(int x, int y, int w, int h, int radius, Color c);
    void roundedRectOutline(int x, int y, int w, int h, int radius, Color c, int thickness);
    void circle(int cx, int cy, int r, Color c);
    void shadeRect(int x, int y, int w, int h, int alpha);

    int textWidth(Font f, const std::string& text);
    int fontHeight(Font f);
    int fontAscent(Font f);
    void drawText(Font f, const std::string& text, int x, int y, Color c);
    void drawTextCentered(Font f, const std::string& text, int cx, int y, Color c);
    void drawTextRight(Font f, const std::string& text, int rightX, int y, Color c);

    Font fontFor(core::TextStyle st) const;
    float measureStyle(core::TextStyle st, const std::string& text);
    int styleAscent(core::TextStyle st);
    int styleLineHeight(core::TextStyle st);
    core::TextMetrics textMetrics() const;
    void drawRun(core::TextStyle st, const std::string& text, int x, int y, Color c);

private:
    struct TextEntry {
        SDL_Texture* tex = nullptr;
        int w = 0, h = 0;
        long long pixels = 0;
        std::list<std::string>::iterator lru;
    };
    struct CornerEntry {
        SDL_Texture* tex = nullptr;
    };

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    TTF_Font* fonts_[static_cast<int>(Font::Count)] = {};
    bool ttfInited_ = false;
    int scale_ = 100;

    std::unordered_map<std::string, TextEntry> textCache_;
    std::list<std::string> textLru_;
    long long cachePixels_ = 0;

    // key = radius * 1000 + thickness
    std::unordered_map<int, CornerEntry> corners_;

    bool loadFonts(std::string* error);
    void closeFonts();
    void clearTextCache();
    void clearCorners();
    SDL_Texture* cornerTexture(int radius, int thickness);
    void drawNinePatch(int x, int y, int w, int h, int radius, int thickness, Color c);
    SDL_Texture* getTextTexture(Font f, Color c, const std::string& text, int* w, int* h);
};

}  // namespace ui
