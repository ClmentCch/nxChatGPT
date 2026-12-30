#include "render.hpp"

#include <cmath>
#include <cstring>

namespace ui {

namespace {

const char* kFontRegular = "romfs:/fonts/DejaVuSans.ttf";
const char* kFontBold = "romfs:/fonts/DejaVuSans-Bold.ttf";
const char* kFontItalic = "romfs:/fonts/DejaVuSans-Oblique.ttf";
const char* kFontMono = "romfs:/fonts/DejaVuSansMono.ttf";

struct FontSpec {
    const char* path;
    int size;
};

// Base sizes in pixels for a 1280x720 canvas at 100% text scale.
const FontSpec kFontSpecs[static_cast<int>(Font::Count)] = {
    {kFontRegular, 23},  // Body
    {kFontBold, 23},     // BodyBold
    {kFontItalic, 23},   // BodyItalic
    {kFontMono, 21},     // Mono
    {kFontBold, 31},     // H1
    {kFontBold, 27},     // H2
    {kFontBold, 24},     // H3
    {kFontRegular, 16},  // Small
    {kFontBold, 16},     // SmallBold
    {kFontBold, 25},     // Title
};

// Replaces invalid UTF-8 sequences and control characters so SDL_ttf never
// fails on API content.
std::string sanitizeText(const std::string& in) {
    std::string out;
    out.reserve(in.size() + 8);
    size_t i = 0;
    while (i < in.size()) {
        unsigned char c = static_cast<unsigned char>(in[i]);
        if (c == '\t') {
            out += "    ";
            ++i;
            continue;
        }
        if (c == '\r' || c == '\n') {
            ++i;
            continue;
        }
        if (c < 0x20 || c == 0x7F) {
            ++i;
            continue;
        }
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
            ++i;
            continue;
        }
        size_t len = 0;
        unsigned int cp = 0;
        if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; }
        bool ok = len > 0 && i + len <= in.size();
        if (ok) {
            for (size_t k = 1; k < len; ++k) {
                unsigned char cc = static_cast<unsigned char>(in[i + k]);
                if ((cc & 0xC0) != 0x80) { ok = false; break; }
                cp = (cp << 6) | (cc & 0x3F);
            }
        }
        if (ok) {
            // Reject overlong / surrogate / out of range values.
            if ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF))) ok = false;
            if (cp >= 0xD800 && cp <= 0xDFFF) ok = false;
        }
        if (!ok) {
            out.push_back('?');
            ++i;
            continue;
        }
        // Characters above U+FFFF (emoji...) are not in DejaVu Sans; render '?'.
        if (cp > 0xFFFF) {
            out.push_back('?');
        } else {
            out.append(in, i, len);
        }
        i += len;
    }
    return out;
}

}  // namespace

Renderer::~Renderer() {
    shutdown();
}

bool Renderer::init(std::string* error) {
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        return false;
    };
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        return fail(std::string("SDL_Init: ") + SDL_GetError());
    }
    window_ = SDL_CreateWindow("ChatGPT", 0, 0, 1280, 720, 0);
    if (!window_) return fail(std::string("SDL_CreateWindow: ") + SDL_GetError());
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_) {
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer_) return fail(std::string("SDL_CreateRenderer: ") + SDL_GetError());
    SDL_RenderSetLogicalSize(renderer_, 1280, 720);
    if (TTF_Init() != 0) {
        return fail(std::string("TTF_Init: ") + TTF_GetError());
    }
    ttfInited_ = true;
    if (!loadFonts(error)) return false;
    return true;
}

void Renderer::shutdown() {
    clearTextCache();
    clearCorners();
    closeFonts();
    if (ttfInited_) {
        TTF_Quit();
        ttfInited_ = false;
    }
    if (renderer_) {
        SDL_DestroyRenderer(renderer_);
        renderer_ = nullptr;
    }
    if (window_) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    SDL_Quit();
}

void Renderer::closeFonts() {
    for (auto& f : fonts_) {
        if (f) {
            TTF_CloseFont(f);
            f = nullptr;
        }
    }
}

bool Renderer::loadFonts(std::string* error) {
    closeFonts();
    for (int i = 0; i < static_cast<int>(Font::Count); ++i) {
        int size = kFontSpecs[i].size * scale_ / 100;
        if (size < 8) size = 8;
        fonts_[i] = TTF_OpenFont(kFontSpecs[i].path, size);
        if (!fonts_[i]) {
            if (error) *error = std::string("Police introuvable: ") + kFontSpecs[i].path + " (" + TTF_GetError() + ")";
            return false;
        }
    }
    return true;
}

void Renderer::setTextScale(int percent) {
    if (percent != 115) percent = 100;
    if (percent == scale_) return;
    scale_ = percent;
    clearTextCache();
    clearCorners();
    loadFonts(nullptr);
}

void Renderer::clearTextCache() {
    for (auto& kv : textCache_) {
        if (kv.second.tex) SDL_DestroyTexture(kv.second.tex);
    }
    textCache_.clear();
    textLru_.clear();
    cachePixels_ = 0;
}

void Renderer::clearCorners() {
    for (auto& kv : corners_) {
        if (kv.second.tex) SDL_DestroyTexture(kv.second.tex);
    }
    corners_.clear();
}

void Renderer::clear(Color c) {
    if (!renderer_) return;
    SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, 255);
    SDL_RenderClear(renderer_);
}

void Renderer::present() {
    if (renderer_) SDL_RenderPresent(renderer_);
}

void Renderer::setClip(int x, int y, int w, int h) {
    if (!renderer_) return;
    SDL_Rect r{x, y, w, h};
    SDL_RenderSetClipRect(renderer_, &r);
}

void Renderer::clearClip() {
    if (renderer_) SDL_RenderSetClipRect(renderer_, nullptr);
}

void Renderer::fillRect(int x, int y, int w, int h, Color c) {
    if (!renderer_ || w <= 0 || h <= 0) return;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, c.a);
    SDL_Rect r{x, y, w, h};
    SDL_RenderFillRect(renderer_, &r);
}

void Renderer::shadeRect(int x, int y, int w, int h, int alpha) {
    fillRect(x, y, w, h, rgba(0, 0, 0, alpha));
}

void Renderer::fillTriangle(float x1, float y1, float x2, float y2, float x3, float y3, Color c) {
    if (!renderer_) return;
    SDL_Vertex v[3];
    v[0].position.x = x1; v[0].position.y = y1;
    v[1].position.x = x2; v[1].position.y = y2;
    v[2].position.x = x3; v[2].position.y = y3;
    SDL_Color col{c.r, c.g, c.b, c.a};
    for (auto& vv : v) {
        vv.color = col;
        vv.tex_coord.x = 0;
        vv.tex_coord.y = 0;
    }
    SDL_RenderGeometry(renderer_, nullptr, v, 3, nullptr, 0);
}

SDL_Texture* Renderer::cornerTexture(int radius, int thickness) {
    if (!renderer_ || radius <= 0) return nullptr;
    if (thickness < 0) thickness = 0;
    if (thickness > radius) thickness = radius;
    int key = radius * 1000 + thickness;
    auto it = corners_.find(key);
    if (it != corners_.end()) return it->second.tex;

    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, radius, radius, 32, SDL_PIXELFORMAT_ABGR8888);
    if (!surf) return nullptr;
    Uint32* px = static_cast<Uint32*>(surf->pixels);
    const int ss = 4;
    const float cx = static_cast<float>(radius);
    const float cy = static_cast<float>(radius);
    const float rOuter = static_cast<float>(radius);
    const float rInner = static_cast<float>(radius - thickness);
    for (int y = 0; y < radius; ++y) {
        for (int x = 0; x < radius; ++x) {
            int covered = 0;
            for (int sy = 0; sy < ss; ++sy) {
                for (int sx = 0; sx < ss; ++sx) {
                    float px_ = static_cast<float>(x) + (sx + 0.5f) / ss;
                    float py_ = static_cast<float>(y) + (sy + 0.5f) / ss;
                    float dx = px_ - cx;
                    float dy = py_ - cy;
                    float d = std::sqrt(dx * dx + dy * dy);
                    bool outer = d <= rOuter;
                    bool inner = thickness > 0 && d <= rInner;
                    if (outer && !inner) ++covered;
                }
            }
            Uint8 a = static_cast<Uint8>(255 * covered / (ss * ss));
            px[y * (surf->pitch / 4) + x] = (static_cast<Uint32>(a) << 24) | 0x00FFFFFFu;
        }
    }
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer_, surf);
    SDL_FreeSurface(surf);
    if (tex) SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    corners_[key].tex = tex;
    return tex;
}

void Renderer::drawNinePatch(int x, int y, int w, int h, int radius, int thickness, Color c) {
    if (!renderer_ || w <= 0 || h <= 0) return;
    int r = radius;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r <= 0) {
        if (thickness <= 0) {
            fillRect(x, y, w, h, c);
        } else {
            fillRect(x, y, w, thickness, c);
            fillRect(x, y + h - thickness, w, thickness, c);
            fillRect(x, y, thickness, h, c);
            fillRect(x + w - thickness, y, thickness, h, c);
        }
        return;
    }
    int t = thickness;
    if (t < 0) t = 0;
    if (t > r) t = r;
    int strip = (t == 0) ? r : t;
    SDL_Texture* tex = cornerTexture(r, t);
    if (!tex) return;

    auto fill = [&](int fx, int fy, int fw, int fh) {
        if (fw <= 0 || fh <= 0) return;
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, c.a);
        SDL_Rect rr{fx, fy, fw, fh};
        SDL_RenderFillRect(renderer_, &rr);
    };
    if (t == 0) {
        fill(x + r, y, w - 2 * r, r);
        fill(x + r, y + h - r, w - 2 * r, r);
        fill(x, y + r, r, h - 2 * r);
        fill(x + w - r, y + r, r, h - 2 * r);
        fill(x + r, y + r, w - 2 * r, h - 2 * r);
    } else {
        fill(x + r, y, w - 2 * r, strip);
        fill(x + r, y + h - strip, w - 2 * r, strip);
        fill(x, y + r, strip, h - 2 * r);
        fill(x + w - strip, y + r, strip, h - 2 * r);
    }

    SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(tex, c.a);
    SDL_Rect dstTL{x, y, r, r};
    SDL_Rect dstTR{x + w - r, y, r, r};
    SDL_Rect dstBL{x, y + h - r, r, r};
    SDL_Rect dstBR{x + w - r, y + h - r, r, r};
    SDL_RenderCopyEx(renderer_, tex, nullptr, &dstTL, 0, nullptr, SDL_FLIP_NONE);
    SDL_RenderCopyEx(renderer_, tex, nullptr, &dstTR, 0, nullptr, SDL_FLIP_HORIZONTAL);
    SDL_RenderCopyEx(renderer_, tex, nullptr, &dstBL, 0, nullptr, SDL_FLIP_VERTICAL);
    SDL_RenderCopyEx(renderer_, tex, nullptr, &dstBR, 0, nullptr,
                     static_cast<SDL_RendererFlip>(SDL_FLIP_HORIZONTAL | SDL_FLIP_VERTICAL));
}

void Renderer::roundedRect(int x, int y, int w, int h, int radius, Color c) {
    drawNinePatch(x, y, w, h, radius, 0, c);
}

void Renderer::roundedRectOutline(int x, int y, int w, int h, int radius, Color c, int thickness) {
    drawNinePatch(x, y, w, h, radius, thickness, c);
}

void Renderer::circle(int cx, int cy, int r, Color c) {
    if (r <= 0) return;
    roundedRect(cx - r, cy - r, 2 * r, 2 * r, r, c);
}

int Renderer::textWidth(Font f, const std::string& text) {
    TTF_Font* font = fonts_[static_cast<int>(f)];
    if (!font || text.empty()) return 0;
    int w = 0, h = 0;
    std::string s = sanitizeText(text);
    if (TTF_SizeUTF8(font, s.c_str(), &w, &h) != 0) return 0;
    return w;
}

int Renderer::fontHeight(Font f) {
    TTF_Font* font = fonts_[static_cast<int>(f)];
    return font ? TTF_FontHeight(font) : 0;
}

int Renderer::fontAscent(Font f) {
    TTF_Font* font = fonts_[static_cast<int>(f)];
    return font ? TTF_FontAscent(font) : 0;
}

SDL_Texture* Renderer::getTextTexture(Font f, Color c, const std::string& text, int* w, int* h) {
    *w = 0;
    *h = 0;
    TTF_Font* font = fonts_[static_cast<int>(f)];
    if (!font || !renderer_) return nullptr;
    std::string clean = sanitizeText(text);
    if (clean.empty()) return nullptr;

    std::string key;
    key.reserve(clean.size() + 8);
    key.push_back(static_cast<char>(f));
    key.push_back(static_cast<char>(c.r));
    key.push_back(static_cast<char>(c.g));
    key.push_back(static_cast<char>(c.b));
    key.push_back(static_cast<char>(c.a));
    key += clean;

    auto it = textCache_.find(key);
    if (it != textCache_.end()) {
        textLru_.splice(textLru_.end(), textLru_, it->second.lru);
        *w = it->second.w;
        *h = it->second.h;
        return it->second.tex;
    }

    SDL_Color col{c.r, c.g, c.b, 255};
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, clean.c_str(), col);
    if (!surf) return nullptr;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer_, surf);
    *w = surf->w;
    *h = surf->h;
    SDL_FreeSurface(surf);
    if (!tex) return nullptr;
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureAlphaMod(tex, c.a);

    TextEntry e;
    e.tex = tex;
    e.w = *w;
    e.h = *h;
    e.pixels = static_cast<long long>(*w) * (*h);
    textLru_.push_back(key);
    e.lru = std::prev(textLru_.end());
    textCache_.emplace(key, e);
    cachePixels_ += e.pixels;

    // Bound the cache to about 24 MB of textures.
    const long long kMaxPixels = 6ll * 1000ll * 1000ll;
    while (cachePixels_ > kMaxPixels && !textLru_.empty()) {
        const std::string& victim = textLru_.front();
        auto vit = textCache_.find(victim);
        if (vit != textCache_.end()) {
            cachePixels_ -= vit->second.pixels;
            if (vit->second.tex) SDL_DestroyTexture(vit->second.tex);
            textCache_.erase(vit);
        }
        textLru_.pop_front();
    }
    return tex;
}

void Renderer::drawText(Font f, const std::string& text, int x, int y, Color c) {
    if (!renderer_ || text.empty()) return;
    int w = 0, h = 0;
    SDL_Texture* tex = getTextTexture(f, c, text, &w, &h);
    if (!tex) return;
    SDL_Rect dst{x, y, w, h};
    SDL_RenderCopy(renderer_, tex, nullptr, &dst);
}

void Renderer::drawTextCentered(Font f, const std::string& text, int cx, int y, Color c) {
    int w = textWidth(f, text);
    drawText(f, text, cx - w / 2, y, c);
}

void Renderer::drawTextRight(Font f, const std::string& text, int rightX, int y, Color c) {
    int w = textWidth(f, text);
    drawText(f, text, rightX - w, y, c);
}

Font Renderer::fontFor(core::TextStyle st) const {
    switch (st) {
        case core::TextStyle::Bold: return Font::BodyBold;
        case core::TextStyle::Italic: return Font::BodyItalic;
        case core::TextStyle::Code: return Font::Mono;
        case core::TextStyle::H1: return Font::H1;
        case core::TextStyle::H2: return Font::H2;
        case core::TextStyle::H3: return Font::H3;
        default: return Font::Body;
    }
}

float Renderer::measureStyle(core::TextStyle st, const std::string& text) {
    return static_cast<float>(textWidth(fontFor(st), text));
}

int Renderer::styleAscent(core::TextStyle st) {
    return fontAscent(fontFor(st));
}

int Renderer::styleLineHeight(core::TextStyle st) {
    switch (st) {
        case core::TextStyle::H1: return fontHeight(Font::H1) + 6;
        case core::TextStyle::H2: return fontHeight(Font::H2) + 6;
        case core::TextStyle::H3: return fontHeight(Font::H3) + 5;
        case core::TextStyle::Code: return fontHeight(Font::Mono) + 3;
        default: return fontHeight(Font::Body) + 3;
    }
}

core::TextMetrics Renderer::textMetrics() const {
    core::TextMetrics m;
    Renderer* self = const_cast<Renderer*>(this);
    m.measure = [self](core::TextStyle st, const std::string& text) {
        return self->measureStyle(st, text);
    };
    m.bodyLine = static_cast<float>(self->styleLineHeight(core::TextStyle::Regular));
    m.codeLine = static_cast<float>(self->styleLineHeight(core::TextStyle::Code));
    m.h1Line = static_cast<float>(self->styleLineHeight(core::TextStyle::H1));
    m.h2Line = static_cast<float>(self->styleLineHeight(core::TextStyle::H2));
    m.h3Line = static_cast<float>(self->styleLineHeight(core::TextStyle::H3));
    return m;
}

void Renderer::drawRun(core::TextStyle st, const std::string& text, int x, int y, Color c) {
    drawText(fontFor(st), text, x, y, c);
}

}  // namespace ui
