// Nintendo Switch platform layer: storage (sdmc + romfs), HTTPS through
// libcurl multi, official software keyboard (swkbd) and controller input.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace platform {

// ------------------------------------------------------------- storage ----
bool initStorage(std::string* error);
void shutdownStorage();
std::string dataDir();
std::string caBundlePath();

int64_t nowSeconds();
int64_t nowMillis();

// ------------------------------------------------------------- network ----
bool initNetwork(std::string* error);
void shutdownNetwork();

class HttpRequest {
public:
    HttpRequest() = default;
    ~HttpRequest();
    HttpRequest(const HttpRequest&) = delete;
    HttpRequest& operator=(const HttpRequest&) = delete;

    // Starts an HTTPS POST. Returns false if the request could not be created;
    // err then contains a readable message.
    bool start(const std::string& url, const std::vector<std::string>& headers,
               const std::string& body, std::string* err);
    void poll();
    void cancel();

    bool active() const { return easy_ != nullptr; }
    bool finished() const { return finished_; }
    bool ok() const { return ok_; }
    long httpStatus() const { return httpStatus_; }
    const std::string& body() const { return body_; }
    const std::string& error() const { return error_; }

private:
    void* easy_ = nullptr;  // CURL*
    bool finished_ = true;
    bool ok_ = false;
    long httpStatus_ = 0;
    std::string body_;
    std::string error_;
    std::string url_;
    char* errorBuffer_ = nullptr;  // CURL_ERROR_SIZE buffer
};

// ------------------------------------------------------------ web applet --
// Opens url in the Nintendo Switch system web browser applet (WebApplet).
// Blocks while the browser is open. Returns true when the applet closed
// normally; returns false and a readable message in err otherwise.
bool openWebPage(const std::string& url, std::string* err);

// ------------------------------------------------------------ keyboard ----
// Opens the official Switch software keyboard. Returns true and sets out when
// the user confirms; returns false on cancel or error.
bool askKeyboard(const std::string& header, const std::string& guide, const std::string& initial,
                 bool password, int maxLength, std::string& out);

// --------------------------------------------------------------- input ----
struct InputFrame {
    bool a = false, b = false, x = false, y = false;
    bool plus = false, minus = false;
    bool zlDown = false, zlHeld = false, zrDown = false, zrHeld = false;
    bool lDown = false, rDown = false;
    bool up = false, down = false, left = false, right = false;  // edges/repeats (D-pad or stick)
    bool holdUp = false, holdDown = false, holdLeft = false, holdRight = false;
    float stickX = 0.0f, stickY = 0.0f;  // left stick, -1..1
    bool quitRequested = false;
    bool appletShouldExit = false;
};

void initInput();
void pollSdl(InputFrame& in);
void pollPad(InputFrame& in);

}  // namespace platform
