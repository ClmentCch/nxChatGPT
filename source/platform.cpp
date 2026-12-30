#include "platform.hpp"

#include <SDL.h>
#include <curl/curl.h>
#include "core/core.hpp"
#include <switch.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sys/stat.h>

namespace platform {

namespace {
std::string g_dataDir;
std::string g_caPath;
bool g_sdmcMounted = false;
bool g_romfsMounted = false;
bool g_netInited = false;
bool g_curlGlobal = false;
CURLM* g_multi = nullptr;
PadState g_pad;
bool g_padInited = false;
}  // namespace

// ================================================================= storage ==

static bool readFileToString(const std::string& path, std::string& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out.clear();
    char buf[8192];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

static bool writeStringToFile(const std::string& path, const std::string& data) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    size_t n = data.empty() ? 0 : std::fwrite(data.data(), 1, data.size(), f);
    bool ok = n == data.size();
    if (std::fclose(f) != 0) ok = false;
    return ok;
}

bool initStorage(std::string* error) {
    Result rc = romfsInit();
    g_romfsMounted = R_SUCCEEDED(rc);

    rc = fsdevMountSdmc();
    g_sdmcMounted = R_SUCCEEDED(rc);

    g_dataDir = "sdmc:/switch/nxChatGPT";
    g_caPath.clear();
    if (!g_sdmcMounted) {
        // Without the SD card we can still run and use romfs for read-only data.
        if (!g_romfsMounted) {
            if (error) *error = "Impossible d'initialiser le stockage (sdmc et romfs).";
            return false;
        }
        if (g_romfsMounted) g_caPath = "romfs:/cacert.pem";
        return true;
    }

    mkdir("sdmc:/switch", 0777);
    mkdir(g_dataDir.c_str(), 0777);

    // Install / refresh the CA bundle on the SD card from romfs.
    std::string caData;
    if (g_romfsMounted && readFileToString("romfs:/cacert.pem", caData)) {
        std::string sdPath = g_dataDir + "/cacert.pem";
        std::string existing;
        bool needCopy = true;
        if (readFileToString(sdPath, existing) && existing.size() == caData.size()) {
            needCopy = false;
        }
        if (needCopy) writeStringToFile(sdPath, caData);
        g_caPath = sdPath;
    }
    return true;
}

void shutdownStorage() {
    if (g_romfsMounted) {
        romfsExit();
        g_romfsMounted = false;
    }
    if (g_sdmcMounted) {
        fsdevUnmountDevice("sdmc");
        g_sdmcMounted = false;
    }
}

std::string dataDir() {
    return g_dataDir;
}

std::string caBundlePath() {
    return g_caPath;
}

int64_t nowSeconds() {
    return static_cast<int64_t>(time(nullptr));
}

int64_t nowMillis() {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return static_cast<int64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

// ================================================================= network ==

bool initNetwork(std::string* error) {
    Result rc = socketInitializeDefault();
    if (R_FAILED(rc)) {
        if (error) *error = "Impossible d'initialiser les sockets.";
        return false;
    }
    CURLcode cres = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (cres != CURLE_OK) {
        if (error) *error = std::string("curl_global_init: ") + curl_easy_strerror(cres);
        return false;
    }
    g_curlGlobal = true;
    g_multi = curl_multi_init();
    if (!g_multi) {
        if (error) *error = "curl_multi_init a échoué.";
        return false;
    }
    g_netInited = true;
    return true;
}

void shutdownNetwork() {
    if (g_multi) {
        curl_multi_cleanup(g_multi);
        g_multi = nullptr;
    }
    if (g_curlGlobal) {
        curl_global_cleanup();
        g_curlGlobal = false;
    }
    if (g_netInited) {
        socketExit();
        g_netInited = false;
    }
}

namespace {

constexpr size_t kMaxResponseBytes = 4u * 1024u * 1024u;

size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* s = static_cast<std::string*>(userdata);
    size_t n = size * nmemb;
    if (s->size() + n > kMaxResponseBytes) return 0;  // aborts the transfer
    s->append(ptr, n);
    return n;
}

struct curl_slist* buildHeaders(const std::vector<std::string>& headers) {
    struct curl_slist* list = nullptr;
    for (const auto& h : headers) list = curl_slist_append(list, h.c_str());
    return list;
}

}  // namespace

HttpRequest::~HttpRequest() {
    cancel();
    if (errorBuffer_) {
        delete[] errorBuffer_;
        errorBuffer_ = nullptr;
    }
}

bool HttpRequest::start(const std::string& url, const std::vector<std::string>& headers,
                        const std::string& body, std::string* err) {
    cancel();
    finished_ = false;
    ok_ = false;
    httpStatus_ = 0;
    body_.clear();
    error_.clear();
    url_ = url;

    if (!g_multi) {
        error_ = "Réseau non initialisé.";
        finished_ = true;
        if (err) *err = error_;
        return false;
    }
    CURL* easy = curl_easy_init();
    if (!easy) {
        error_ = "Impossible de créer la requête HTTPS.";
        finished_ = true;
        if (err) *err = error_;
        return false;
    }
    if (!errorBuffer_) errorBuffer_ = new char[CURL_ERROR_SIZE];
    errorBuffer_[0] = '\0';

    curl_easy_setopt(easy, CURLOPT_URL, url_.c_str());
    curl_easy_setopt(easy, CURLOPT_POST, 1L);
    curl_easy_setopt(easy, CURLOPT_POSTFIELDS, body.data());
    curl_easy_setopt(easy, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size()));
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(easy, CURLOPT_WRITEDATA, &body_);
    curl_easy_setopt(easy, CURLOPT_ERRORBUFFER, errorBuffer_);
    curl_easy_setopt(easy, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(easy, CURLOPT_TIMEOUT, 240L);
    curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(easy, CURLOPT_MAXREDIRS, 3L);
    curl_easy_setopt(easy, CURLOPT_USERAGENT, "nxChatGPT/1.0.1");
    curl_easy_setopt(easy, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(easy, CURLOPT_SSL_VERIFYHOST, 2L);
    if (!g_caPath.empty()) {
        curl_easy_setopt(easy, CURLOPT_CAINFO, g_caPath.c_str());
    }
    struct curl_slist* hdrs = buildHeaders(headers);
    if (hdrs) curl_easy_setopt(easy, CURLOPT_HTTPHEADER, hdrs);

    CURLMcode mc = curl_multi_add_handle(g_multi, easy);
    if (mc != CURLM_OK) {
        curl_easy_setopt(easy, CURLOPT_HTTPHEADER, nullptr);
        if (hdrs) curl_slist_free_all(hdrs);
        curl_easy_cleanup(easy);
        error_ = std::string("curl_multi_add_handle: ") + curl_multi_strerror(mc);
        finished_ = true;
        if (err) *err = error_;
        return false;
    }
    easy_ = easy;
    // Remember the header list to free it later: store it through a private pointer.
    curl_easy_setopt(easy, CURLOPT_PRIVATE, hdrs);
    return true;
}

void HttpRequest::poll() {
    if (!easy_ || !g_multi || finished_) return;
    int running = 0;
    CURLMcode mc = curl_multi_perform(g_multi, &running);
    if (mc != CURLM_OK) {
        cancel();
        finished_ = true;
        ok_ = false;
        error_ = std::string("curl_multi_perform: ") + curl_multi_strerror(mc);
        return;
    }
    CURLMsg* msg = nullptr;
    int pending = 0;
    while ((msg = curl_multi_info_read(g_multi, &pending))) {
        if (msg->msg != CURLMSG_DONE) continue;
        CURL* easy = msg->easy_handle;
        if (easy != easy_) continue;
        CURLcode result = msg->data.result;
        long status = 0;
        curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &status);
        httpStatus_ = status;
        if (result == CURLE_OK) {
            ok_ = true;
        } else {
            ok_ = false;
            error_ = core::describeCurlError(static_cast<int>(result));
            if (errorBuffer_ && errorBuffer_[0] != '\0' && result == CURLE_PEER_FAILED_VERIFICATION) {
                error_ += std::string(" (") + errorBuffer_ + ")";
            }
        }
        void* hdrs = nullptr;
        curl_easy_getinfo(easy, CURLINFO_PRIVATE, &hdrs);
        curl_multi_remove_handle(g_multi, easy);
        curl_easy_cleanup(easy);
        if (hdrs) curl_slist_free_all(static_cast<struct curl_slist*>(hdrs));
        easy_ = nullptr;
        finished_ = true;
        return;
    }
}

void HttpRequest::cancel() {
    if (easy_ && g_multi) {
        CURL* easy = static_cast<CURL*>(easy_);
        void* hdrs = nullptr;
        curl_easy_getinfo(easy, CURLINFO_PRIVATE, &hdrs);
        curl_multi_remove_handle(g_multi, easy);
        curl_easy_cleanup(easy);
        if (hdrs) curl_slist_free_all(static_cast<struct curl_slist*>(hdrs));
    }
    easy_ = nullptr;
    finished_ = true;
    ok_ = false;
}

// ============================================================= web applet ==

bool openWebPage(const std::string& url, std::string* err) {
    WebCommonConfig config;
    WebCommonReply reply;
    Result rc = webPageCreate(&config, url.c_str());
    if (R_FAILED(rc)) {
        if (err) *err = "Impossible de préparer le navigateur intégré (webPageCreate).";
        return false;
    }
    // Autorise toutes les URL http/https : le site et ses pages de connexion.
    rc = webConfigSetWhitelist(&config, "^https?://.*");
    if (R_FAILED(rc)) {
        if (err) *err = "Impossible de configurer la liste des sites autorisés (webConfigSetWhitelist).";
        return false;
    }
    rc = webConfigShow(&config, &reply);
    if (R_FAILED(rc)) {
        if (err) *err = "Le navigateur intégré n'a pas pu s'ouvrir (webConfigShow).";
        return false;
    }
    WebExitReason reason = WebExitReason_UnknownE;
    if (R_SUCCEEDED(webReplyGetExitReason(&reply, &reason)) && reason == WebExitReason_ErrorDialog) {
        if (err) *err = "Le site n'a pas pu se charger. Vérifie la connexion Internet et la date de la console.";
        return false;
    }
    return true;
}

// ================================================================ keyboard ==

bool askKeyboard(const std::string& header, const std::string& guide, const std::string& initial,
                 bool password, int maxLength, std::string& out) {
    SwkbdConfig kbd;
    Result rc = swkbdCreate(&kbd, 0);
    if (R_FAILED(rc)) return false;

    if (password) {
        swkbdConfigMakePresetPassword(&kbd);
    } else {
        swkbdConfigMakePresetDefault(&kbd);
    }
    if (maxLength > 500) maxLength = 500;
    if (maxLength < 1) maxLength = 500;
    swkbdConfigSetStringLenMax(&kbd, static_cast<u32>(maxLength));
    swkbdConfigSetStringLenMin(&kbd, 0);
    if (!header.empty()) swkbdConfigSetHeaderText(&kbd, header.c_str());
    if (!guide.empty()) swkbdConfigSetGuideText(&kbd, guide.c_str());
    if (!initial.empty()) swkbdConfigSetInitialText(&kbd, initial.c_str());

    static char buf[0x1000] __attribute__((aligned(0x1000)));
    std::memset(buf, 0, sizeof(buf));
    rc = swkbdShow(&kbd, buf, sizeof(buf));
    swkbdClose(&kbd);
    if (R_FAILED(rc)) return false;
    out = std::string(buf);
    return true;
}

// =================================================================== input ==

void initInput() {
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&g_pad);
    g_padInited = true;
}

void pollSdl(InputFrame& in) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
            in.quitRequested = true;
        } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) {
            in.quitRequested = true;
        }
    }
}

void pollPad(InputFrame& in) {
    // SDL's video/event pump already calls appletMainLoop(); SDL_QUIT handles exit requests.
    if (!g_padInited) return;
    padUpdate(&g_pad);
    u64 down = padGetButtonsDown(&g_pad);
    u64 held = padGetButtons(&g_pad);

    in.a = (down & HidNpadButton_A) != 0;
    in.b = (down & HidNpadButton_B) != 0;
    in.x = (down & HidNpadButton_X) != 0;
    in.y = (down & HidNpadButton_Y) != 0;
    in.plus = (down & HidNpadButton_Plus) != 0;
    in.minus = (down & HidNpadButton_Minus) != 0;
    in.lDown = (down & HidNpadButton_L) != 0;
    in.rDown = (down & HidNpadButton_R) != 0;
    in.zlDown = (down & HidNpadButton_ZL) != 0;
    in.zlHeld = (held & HidNpadButton_ZL) != 0;
    in.zrDown = (down & HidNpadButton_ZR) != 0;
    in.zrHeld = (held & HidNpadButton_ZR) != 0;
    in.up = (down & HidNpadButton_AnyUp) != 0;
    in.down = (down & HidNpadButton_AnyDown) != 0;
    in.left = (down & HidNpadButton_AnyLeft) != 0;
    in.right = (down & HidNpadButton_AnyRight) != 0;
    in.holdUp = (held & HidNpadButton_AnyUp) != 0;
    in.holdDown = (held & HidNpadButton_AnyDown) != 0;
    in.holdLeft = (held & HidNpadButton_AnyLeft) != 0;
    in.holdRight = (held & HidNpadButton_AnyRight) != 0;

    HidAnalogStickState st = padGetStickPos(&g_pad, 0);
    float sx = static_cast<float>(st.x) / 32767.0f;
    float sy = static_cast<float>(st.y) / 32767.0f;
    if (sx > 1.0f) sx = 1.0f;
    if (sx < -1.0f) sx = -1.0f;
    if (sy > 1.0f) sy = 1.0f;
    if (sy < -1.0f) sy = -1.0f;
    in.stickX = sx;
    in.stickY = sy;
}

}  // namespace platform
