// Portable logic of nxChatGPT: data model, local storage, OpenAI-compatible
// chat completions protocol and Markdown-lite layout.
// This file is compiled for the Switch and also for the host unit tests.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "json.hpp"

namespace core {

// ---------------------------------------------------------------- model ----

enum class Role : uint8_t { User = 0, Assistant = 1 };

struct Message {
    Role role = Role::User;
    std::string content;
    int64_t timestamp = 0;
};

struct Conversation {
    std::string id;
    std::string title;
    int64_t created_at = 0;
    int64_t updated_at = 0;
    std::vector<Message> messages;
};

struct Config {
    std::string api_key;
    std::string base_url = "https://api.openai.com/v1";
    // Default model: GPT-6.1 Terra, fast and cost efficient (see README).
    std::string model = "gpt-6.1-terra";
    std::string system_prompt = "You are ChatGPT, a helpful AI assistant. Answer clearly and concisely.";
    int text_scale = 100;  // 100 = normal, 115 = large
};

// Models suggested in the settings screen (the model id stays editable).
const std::vector<std::string>& modelPresets();

// ------------------------------------------------------------- utilities ----

std::string trim(const std::string& s);
std::string trimRight(const std::string& s);
std::string toLowerAscii(const std::string& s);
bool startsWith(const std::string& s, const std::string& prefix);
std::string replaceAll(std::string s, const std::string& from, const std::string& to);
std::string formatLocalTime(int64_t epochSeconds, const char* fmt);
std::string makeConversationId(int64_t epochMillis, int bump);
std::string makeTitle(const std::string& firstUserMessage, size_t maxChars = 46);
std::string truncateUtf8(const std::string& s, size_t maxBytes, bool withEllipsis = true);
size_t utf8CodepointCount(const std::string& s);
// Returns the byte length of the UTF-8 sequence starting at s[i].
size_t utf8SeqLen(const std::string& s, size_t i);
std::string maskSecret(const std::string& secret);

// -------------------------------------------------------------- storage ----

Json configToJson(const Config& cfg);
Config configFromJson(const Json& j);
bool loadConfig(const std::string& dir, Config& out, std::string* error);
bool saveConfig(const std::string& dir, const Config& cfg, std::string* error);

Json conversationsToJson(const std::vector<Conversation>& list, const std::string& activeId);
bool loadConversations(const std::string& dir, std::vector<Conversation>& out,
                       std::string& activeId, std::string* error);
bool saveConversations(const std::string& dir, const std::vector<Conversation>& list,
                       const std::string& activeId, std::string* error);

// ------------------------------------------------------------------ API ----

// Builds the full chat/completions endpoint URL from a base URL.
// Returns "" when the URL is not a valid http(s) URL.
std::string chatCompletionsUrl(const std::string& baseUrl);

// Builds the JSON request body for POST /chat/completions.
std::string buildChatRequestJson(const Config& cfg, const std::vector<Message>& history);

struct CompletionResult {
    bool ok = false;
    std::string content;
    std::string error;
    long httpStatus = 0;
};

// Parses the HTTP response of the API. transportOk == false means the request
// failed before an HTTP status was received; transportError then describes it.
CompletionResult parseChatResponse(long httpStatus, const std::string& body,
                                   const std::string& transportError, bool transportOk);

// Maps a libcurl error code (CURLE_*) to a readable French message.
std::string describeCurlError(int code);

// --------------------------------------------------- Markdown-lite layout ----

enum class TextStyle : uint8_t { Regular = 0, Bold, Italic, Code, H1, H2, H3 };

struct TextRun {
    std::string text;
    TextStyle style = TextStyle::Regular;
};

struct TextLine {
    std::vector<TextRun> runs;
    int indent = 0;        // left indent in pixels
    int spaceBefore = 0;   // extra space above this line in pixels
    int lineHeight = 32;   // total height of the line in pixels
    bool code = false;     // part of a fenced code block
    bool codeFirst = false;
    bool codeLast = false;
    bool quote = false;    // blockquote line
    bool divider = false;  // horizontal rule
};

struct TextMetrics {
    // Pixel width of text rendered with the given style.
    std::function<float(TextStyle, const std::string&)> measure;
    float bodyLine = 32.0f;
    float codeLine = 30.0f;
    float h1Line = 44.0f;
    float h2Line = 38.0f;
    float h3Line = 34.0f;
};

// Converts Markdown-ish text (headings, lists, quotes, fenced code, **bold**,
// *italic*, `code`) into wrapped lines for a column of maxWidth pixels.
std::vector<TextLine> layoutMarkdown(const std::string& text, int maxWidth,
                                     const TextMetrics& metrics);

}  // namespace core
