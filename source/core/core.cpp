#include "core.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace core {

// =============================================================== utilities ==

std::string trim(const std::string& s) {
    size_t b = 0;
    size_t e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\n' || s[b] == '\r' || s[b] == '\f' || s[b] == '\v')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\n' || s[e - 1] == '\r' || s[e - 1] == '\f' || s[e - 1] == '\v')) --e;
    return s.substr(b, e - b);
}

std::string trimRight(const std::string& s) {
    size_t e = s.size();
    while (e > 0 && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\n' || s[e - 1] == '\r')) --e;
    return s.substr(0, e);
}

std::string toLowerAscii(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

bool startsWith(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    if (from.empty()) return s;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

std::string formatLocalTime(int64_t epochSeconds, const char* fmt) {
    time_t t = static_cast<time_t>(epochSeconds);
    struct tm tmv;
    std::memset(&tmv, 0, sizeof(tmv));
    localtime_r(&t, &tmv);
    char buf[96];
    buf[0] = '\0';
    std::strftime(buf, sizeof(buf), fmt, &tmv);
    return std::string(buf);
}

std::string makeConversationId(int64_t epochMillis, int bump) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "c%llx%02x", static_cast<unsigned long long>(epochMillis), bump & 0xFF);
    return std::string(buf);
}

std::string makeTitle(const std::string& firstUserMessage, size_t maxChars) {
    std::string t = firstUserMessage;
    // First non-empty line.
    std::string line;
    size_t start = 0;
    while (start <= t.size()) {
        size_t nl = t.find('\n', start);
        std::string cur = t.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        cur = trim(cur);
        if (!cur.empty()) {
            line = cur;
            break;
        }
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    // Strip simple Markdown markers.
    for (const char* marker : {"**", "__", "```", "`", "#", "> "}) {
        line = replaceAll(line, marker, "");
    }
    // Collapse whitespace.
    std::string clean;
    bool prevSpace = false;
    for (char c : line) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!prevSpace && !clean.empty()) clean.push_back(' ');
            prevSpace = true;
        } else {
            clean.push_back(c);
            prevSpace = false;
        }
    }
    clean = trim(clean);
    if (clean.empty()) return "Nouvelle conversation";
    // Truncate by codepoints.
    size_t count = 0;
    size_t i = 0;
    while (i < clean.size()) {
        size_t len = utf8SeqLen(clean, i);
        if (count >= maxChars) {
            clean.resize(i);
            clean += "\xE2\x80\xA6";  // U+2026 ellipsis
            break;
        }
        i += len;
        ++count;
    }
    return clean;
}

size_t utf8SeqLen(const std::string& s, size_t i) {
    if (i >= s.size()) return 0;
    unsigned char c = static_cast<unsigned char>(s[i]);
    size_t len = 1;
    if ((c & 0xE0) == 0xC0) len = 2;
    else if ((c & 0xF0) == 0xE0) len = 3;
    else if ((c & 0xF8) == 0xF0) len = 4;
    if (i + len > s.size()) len = 1;
    return len;
}

size_t utf8CodepointCount(const std::string& s) {
    size_t count = 0;
    size_t i = 0;
    while (i < s.size()) {
        i += utf8SeqLen(s, i);
        ++count;
    }
    return count;
}

std::string truncateUtf8(const std::string& s, size_t maxBytes, bool withEllipsis) {
    if (s.size() <= maxBytes) return s;
    const std::string ell = "\xE2\x80\xA6";
    size_t budget = maxBytes;
    if (withEllipsis) {
        if (budget <= ell.size()) return s.substr(0, 0);
        budget -= ell.size();
    }
    size_t cut = 0;
    while (cut < s.size()) {
        size_t len = utf8SeqLen(s, cut);
        if (cut + len > budget) break;
        cut += len;
    }
    std::string out = s.substr(0, cut);
    if (withEllipsis) out += ell;
    return out;
}

std::string maskSecret(const std::string& secret) {
    if (secret.empty()) return "Non définie";
    if (secret.size() <= 4) return "••••";
    return "••••••••" + secret.substr(secret.size() - 4);
}

const std::vector<std::string>& modelPresets() {
    static const std::vector<std::string> kPresets = {
        "gpt-6-luna",
        "gpt-6.1-terra",
        "gpt-6.2-sol",
        "gpt-6.3-astra",
    };
    return kPresets;
}

// ================================================================= storage ==

namespace {

std::string joinPath(const std::string& dir, const std::string& name) {
    if (dir.empty()) return name;
    if (dir.back() == '/') return dir + name;
    return dir + "/" + name;
}

bool readWholeFile(const std::string& path, std::string& out, bool& missing) {
    missing = false;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        missing = true;
        return false;
    }
    out.clear();
    char buf[8192];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        out.append(buf, n);
        if (out.size() > 32u * 1024u * 1024u) {
            std::fclose(f);
            return false;
        }
    }
    bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

bool writeWholeFile(const std::string& path, const std::string& data, std::string* error) {
    std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) {
        if (error) *error = "Impossible d'écrire " + path;
        return false;
    }
    size_t written = data.empty() ? 0 : std::fwrite(data.data(), 1, data.size(), f);
    bool ok = (written == data.size());
    if (std::fclose(f) != 0) ok = false;
    if (!ok) {
        std::remove(tmp.c_str());
        if (error) *error = "Erreur d'écriture sur " + path;
        return false;
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        // Some filesystems do not replace existing files on rename.
        std::remove(path.c_str());
        if (std::rename(tmp.c_str(), path.c_str()) != 0) {
            std::remove(tmp.c_str());
            if (error) *error = "Impossible de finaliser " + path;
            return false;
        }
    }
    return true;
}

}  // namespace

Json configToJson(const Config& cfg) {
    Json j = Json::object();
    j.set("version", Json::integer(1));
    j.set("api_key", Json::string(cfg.api_key));
    j.set("base_url", Json::string(cfg.base_url));
    j.set("model", Json::string(cfg.model));
    j.set("system_prompt", Json::string(cfg.system_prompt));
    j.set("text_scale", Json::integer(cfg.text_scale));
    return j;
}

Config configFromJson(const Json& j) {
    Config c;
    if (!j.isObject()) return c;
    c.api_key = trim(j["api_key"].asStringOr(""));
    std::string base = trim(j["base_url"].asStringOr(""));
    if (!base.empty()) c.base_url = base;
    std::string model = trim(j["model"].asStringOr(""));
    if (!model.empty()) c.model = model;
    const Json* sp = j.find("system_prompt");
    if (sp && sp->isString()) c.system_prompt = sp->asString();
    long long scale = j["text_scale"].asInt(100);
    c.text_scale = (scale == 115) ? 115 : 100;
    return c;
}

bool loadConfig(const std::string& dir, Config& out, std::string* error) {
    std::string path = joinPath(dir, "config.json");
    std::string raw;
    bool missing = false;
    if (!readWholeFile(path, raw, missing)) {
        if (missing) return true;  // defaults
        if (error) *error = "Lecture impossible de config.json";
        return false;
    }
    Json j;
    std::string perr;
    if (!Json::parse(raw, j, &perr)) {
        if (error) *error = "config.json invalide : " + perr;
        return false;
    }
    out = configFromJson(j);
    return true;
}

bool saveConfig(const std::string& dir, const Config& cfg, std::string* error) {
    return writeWholeFile(joinPath(dir, "config.json"), configToJson(cfg).dump(), error);
}

Json conversationsToJson(const std::vector<Conversation>& list, const std::string& activeId) {
    Json root = Json::object();
    root.set("version", Json::integer(1));
    root.set("active", Json::string(activeId));
    Json arr = Json::array();
    for (const auto& c : list) {
        Json jc = Json::object();
        jc.set("id", Json::string(c.id));
        jc.set("title", Json::string(c.title));
        jc.set("created_at", Json::integer(c.created_at));
        jc.set("updated_at", Json::integer(c.updated_at));
        Json msgs = Json::array();
        for (const auto& m : c.messages) {
            Json jm = Json::object();
            jm.set("role", Json::string(m.role == Role::User ? "user" : "assistant"));
            jm.set("content", Json::string(m.content));
            jm.set("ts", Json::integer(m.timestamp));
            msgs.push(std::move(jm));
        }
        jc.set("messages", std::move(msgs));
        arr.push(std::move(jc));
    }
    root.set("conversations", std::move(arr));
    return root;
}

bool loadConversations(const std::string& dir, std::vector<Conversation>& out,
                       std::string& activeId, std::string* error) {
    out.clear();
    activeId.clear();
    std::string raw;
    bool missing = false;
    if (!readWholeFile(joinPath(dir, "conversations.json"), raw, missing)) {
        if (missing) return true;
        if (error) *error = "Lecture impossible de conversations.json";
        return false;
    }
    Json root;
    std::string perr;
    if (!Json::parse(raw, root, &perr)) {
        if (error) *error = "conversations.json invalide : " + perr;
        return false;
    }
    if (!root.isObject()) return true;
    const Json* arr = root.find("conversations");
    if (arr && arr->isArray()) {
        for (const auto& jc : arr->items()) {
            if (!jc.isObject()) continue;
            Conversation c;
            c.id = jc["id"].asStringOr("");
            if (c.id.empty()) continue;
            c.title = jc["title"].asStringOr("Nouvelle conversation");
            if (c.title.empty()) c.title = "Nouvelle conversation";
            c.created_at = jc["created_at"].asInt(0);
            c.updated_at = jc["updated_at"].asInt(c.created_at);
            const Json* msgs = jc.find("messages");
            if (msgs && msgs->isArray()) {
                for (const auto& jm : msgs->items()) {
                    if (!jm.isObject()) continue;
                    std::string role = jm["role"].asStringOr("");
                    const Json* content = jm.find("content");
                    if (!content || !content->isString()) continue;
                    Message m;
                    if (role == "user") m.role = Role::User;
                    else if (role == "assistant") m.role = Role::Assistant;
                    else continue;
                    m.content = content->asString();
                    m.timestamp = jm["ts"].asInt(0);
                    c.messages.push_back(std::move(m));
                }
            }
            out.push_back(std::move(c));
            if (out.size() >= 200) break;
        }
    }
    std::string active = root["active"].asStringOr("");
    for (const auto& c : out) {
        if (c.id == active) {
            activeId = active;
            break;
        }
    }
    return true;
}

bool saveConversations(const std::string& dir, const std::vector<Conversation>& list,
                       const std::string& activeId, std::string* error) {
    return writeWholeFile(joinPath(dir, "conversations.json"), conversationsToJson(list, activeId).dump(), error);
}

// ===================================================================== API ==

std::string chatCompletionsUrl(const std::string& baseUrl) {
    std::string u = trim(baseUrl);
    while (!u.empty() && u.back() == '/') u.pop_back();
    if (u.empty()) return "";
    if (!startsWith(u, "http://") && !startsWith(u, "https://")) return "";
    const std::string suffix = "/chat/completions";
    if (u.size() >= suffix.size() &&
        u.compare(u.size() - suffix.size(), suffix.size(), suffix) == 0) {
        return u;
    }
    return u + suffix;
}

std::string buildChatRequestJson(const Config& cfg, const std::vector<Message>& history) {
    const size_t kMaxMessages = 60;
    const size_t kMaxChars = 120000;

    size_t start = history.size() > kMaxMessages ? history.size() - kMaxMessages : 0;
    size_t total = 0;
    for (size_t i = start; i < history.size(); ++i) total += history[i].content.size();
    while (start + 1 < history.size() && total > kMaxChars) {
        total -= history[start].content.size();
        ++start;
    }
    // The first non-system message should be a user message.
    while (start + 1 < history.size() && history[start].role != Role::User) ++start;

    Json messages = Json::array();
    std::string sys = trim(cfg.system_prompt);
    if (!sys.empty()) {
        Json m = Json::object();
        m.set("role", Json::string("system"));
        m.set("content", Json::string(sys));
        messages.push(std::move(m));
    }
    for (size_t i = start; i < history.size(); ++i) {
        Json m = Json::object();
        m.set("role", Json::string(history[i].role == Role::User ? "user" : "assistant"));
        m.set("content", Json::string(history[i].content));
        messages.push(std::move(m));
    }

    Json root = Json::object();
    root.set("model", Json::string(trim(cfg.model)));
    root.set("messages", std::move(messages));
    root.set("stream", Json::boolean(false));
    return root.dump();
}

namespace {

std::string extractApiError(const Json& root) {
    if (!root.isObject()) return "";
    const Json* err = root.find("error");
    if (err) {
        if (err->isString()) return err->asString();
        if (err->isObject()) {
            const Json* msg = err->find("message");
            if (msg && msg->isString()) return msg->asString();
            const Json* code = err->find("code");
            if (code && code->isString()) return code->asString();
        }
    }
    const Json* msg = root.find("message");
    if (msg && msg->isString()) return msg->asString();
    const Json* detail = root.find("detail");
    if (detail && detail->isString()) return detail->asString();
    return "";
}

}  // namespace

CompletionResult parseChatResponse(long httpStatus, const std::string& body,
                                   const std::string& transportError, bool transportOk) {
    CompletionResult r;
    r.httpStatus = httpStatus;
    if (!transportOk) {
        r.error = transportError.empty() ? "Erreur réseau inconnue." : transportError;
        return r;
    }

    Json root;
    std::string perr;
    bool parsed = Json::parse(body, root, &perr);
    std::string apiMsg = parsed ? extractApiError(root) : "";
    if (apiMsg.size() > 400) apiMsg = truncateUtf8(apiMsg, 400);

    if (httpStatus < 200 || httpStatus >= 300) {
        std::string detail;
        if (!apiMsg.empty()) {
            detail = " Détail : " + apiMsg;
        } else if (!trim(body).empty()) {
            detail = " Détail : " + truncateUtf8(trim(body), 200);
        }
        char code[32];
        std::snprintf(code, sizeof(code), "%ld", httpStatus);
        switch (httpStatus) {
            case 400:
                r.error = std::string("Requête refusée par l'API (400). Vérifiez le modèle dans les paramètres (Y).") + detail;
                break;
            case 401:
                r.error = std::string("Clé API refusée (401). Vérifiez votre clé dans les paramètres (Y).") + detail;
                break;
            case 403:
                r.error = std::string("Accès refusé par l'API (403).") + detail;
                break;
            case 404:
                r.error = std::string("Endpoint ou modèle introuvable (404). Vérifiez l'URL de base et le modèle (Y).") + detail;
                break;
            case 429:
                r.error = std::string("Limite de requêtes ou quota atteint (429). Réessayez plus tard.") + detail;
                break;
            default:
                if (httpStatus >= 500) {
                    r.error = std::string("Erreur du serveur de l'API (") + code + "). Réessayez plus tard." + detail;
                } else {
                    r.error = std::string("Erreur de l'API (HTTP ") + code + ")." + detail;
                }
                break;
        }
        return r;
    }

    if (!parsed) {
        r.error = "Réponse illisible de l'API (JSON invalide).";
        return r;
    }
    if (root.isObject() && root.find("error")) {
        r.error = apiMsg.empty() ? "L'API a renvoyé une erreur." : ("Erreur de l'API : " + apiMsg);
        return r;
    }

    const Json* choices = root.find("choices");
    if (!choices || !choices->isArray() || choices->size() == 0) {
        r.error = "L'API a renvoyé une réponse sans contenu.";
        return r;
    }
    const Json& choice = choices->at(0);
    std::string content;
    if (choice.isObject()) {
        const Json* msg = choice.find("message");
        if (msg && msg->isObject()) {
            const Json* c = msg->find("content");
            if (c) {
                if (c->isString()) {
                    content = c->asString();
                } else if (c->isArray()) {
                    for (const auto& part : c->items()) {
                        if (part.isString()) {
                            content += part.asString();
                        } else if (part.isObject()) {
                            const Json* txt = part.find("text");
                            if (txt && txt->isString()) content += txt->asString();
                        }
                    }
                }
            }
            if (content.empty()) {
                const Json* refusal = msg->find("refusal");
                if (refusal && refusal->isString()) content = refusal->asString();
            }
        }
        if (content.empty()) {
            const Json* txt = choice.find("text");
            if (txt && txt->isString()) content = txt->asString();
        }
    }

    content = trim(content);
    if (content.empty()) {
        const Json* fr = choice.find("finish_reason");
        if (fr && fr->isString() && fr->asString() == "content_filter") {
            r.error = "Réponse bloquée par le filtre de contenu de l'API.";
        } else {
            r.error = "L'API a renvoyé une réponse vide.";
        }
        return r;
    }
    r.ok = true;
    r.content = std::move(content);
    return r;
}

std::string describeCurlError(int code) {
    switch (code) {
        case 1: return "Réseau : protocole ou option non pris en charge.";
        case 3: return "Réseau : URL mal formée.";
        case 5: return "Réseau : serveur proxy introuvable.";
        case 6: return "Réseau : impossible de résoudre le nom du serveur. Vérifiez la Wi-Fi et l'URL de base (Y).";
        case 7: return "Réseau : connexion impossible. Vérifiez la Wi-Fi de la console.";
        case 23: return "Réseau : réponse trop volumineuse.";
        case 28: return "Réseau : délai d'attente dépassé. Vérifiez la Wi-Fi et réessayez.";
        case 35: return "Réseau : échec de la connexion sécurisée TLS.";
        case 51:
        case 58:
        case 60:
        case 77:
        case 83: return "Réseau : certificat HTTPS refusé. Vérifiez la date de la console et le bundle de certificats.";
        case 52: return "Réseau : le serveur n'a pas répondu.";
        case 55: return "Réseau : échec d'envoi de la requête.";
        case 56: return "Réseau : connexion interrompue pendant la réception.";
        case 9: return "Réseau : accès refusé (erreur d'authentification au serveur).";
        default: {
            char buf[80];
            std::snprintf(buf, sizeof(buf), "Réseau : erreur de communication (code %d).", code);
            return std::string(buf);
        }
    }
}

// ================================================================ Markdown ==

namespace {

using RunList = std::vector<TextRun>;

void appendRun(RunList& runs, const std::string& text, TextStyle style) {
    if (text.empty()) return;
    if (!runs.empty() && runs.back().style == style) {
        runs.back().text += text;
    } else {
        runs.push_back(TextRun{text, style});
    }
}

// Parses inline Markdown: **bold**, *italic* / _italic_, `code`, into runs.
RunList parseInline(const std::string& text, TextStyle base = TextStyle::Regular) {
    RunList out;
    std::string plain;
    auto flush = [&]() {
        if (!plain.empty()) {
            appendRun(out, plain, base);
            plain.clear();
        }
    };
    size_t i = 0;
    const size_t n = text.size();
    while (i < n) {
        char c = text[i];
        if (c == '\\' && i + 1 < n && (text[i + 1] == '*' || text[i + 1] == '_' || text[i + 1] == '`')) {
            plain.push_back(text[i + 1]);
            i += 2;
            continue;
        }
        if (c == '`') {
            size_t end = text.find('`', i + 1);
            if (end != std::string::npos && end > i + 1) {
                flush();
                appendRun(out, text.substr(i + 1, end - i - 1), TextStyle::Code);
                i = end + 1;
                continue;
            }
        }
        if (c == '*' && i + 1 < n && text[i + 1] == '*') {
            size_t end = text.find("**", i + 2);
            if (end != std::string::npos && end > i + 2) {
                flush();
                // Nested inline code inside bold is rare; keep it as bold text.
                appendRun(out, text.substr(i + 2, end - i - 2), base == TextStyle::Regular ? TextStyle::Bold : base);
                i = end + 2;
                continue;
            }
        }
        if ((c == '*' || c == '_') && i + 1 < n && text[i + 1] != ' ' && text[i + 1] != c) {
            size_t end = text.find(c, i + 1);
            if (end != std::string::npos && end > i + 1 && text[end - 1] != ' ') {
                flush();
                appendRun(out, text.substr(i + 1, end - i - 1), TextStyle::Italic);
                i = end + 1;
                continue;
            }
        }
        plain.push_back(c);
        ++i;
    }
    flush();
    return out;
}

struct Token {
    std::string text;
    TextStyle style;
    bool spaceBefore = true;  // there was whitespace before this token
};

// Splits runs into word tokens; words are separated by ASCII spaces. A style
// change inside a word flushes the token but glues the next one (no space).
std::vector<Token> tokenize(const RunList& runs) {
    std::vector<Token> tokens;
    std::string cur;
    TextStyle curStyle = TextStyle::Regular;
    bool curSpace = true;
    bool pendingSpace = true;
    auto flush = [&]() {
        if (!cur.empty()) {
            tokens.push_back(Token{cur, curStyle, curSpace});
            cur.clear();
        }
    };
    for (const auto& run : runs) {
        if (!cur.empty() && curStyle != run.style) {
            flush();
            pendingSpace = false;
        }
        for (size_t i = 0; i < run.text.size(); ++i) {
            char c = run.text[i];
            if (c == ' ' || c == '\t') {
                flush();
                pendingSpace = true;
            } else {
                if (cur.empty()) {
                    curStyle = run.style;
                    curSpace = pendingSpace;
                    pendingSpace = false;
                }
                cur.push_back(c);
            }
        }
    }
    flush();
    return tokens;
}

std::vector<std::string> splitTokenByWidth(const std::string& token, TextStyle style, float maxW,
                                           const TextMetrics& m) {
    std::vector<std::string> chunks;
    std::string cur;
    size_t i = 0;
    while (i < token.size()) {
        size_t len = utf8SeqLen(token, i);
        std::string next = cur + token.substr(i, len);
        if (!cur.empty() && m.measure(style, next) > maxW) {
            chunks.push_back(cur);
            cur = token.substr(i, len);
        } else {
            cur = next;
        }
        i += len;
    }
    if (!cur.empty()) chunks.push_back(cur);
    return chunks;
}

float runsWidth(const RunList& runs, const TextMetrics& m) {
    float w = 0;
    for (const auto& r : runs) w += m.measure(r.style, r.text);
    return w;
}

int lineHeightFor(const RunList& runs, const TextMetrics& m) {
    float h = m.bodyLine;
    for (const auto& r : runs) {
        float rh = m.bodyLine;
        switch (r.style) {
            case TextStyle::Code: rh = m.codeLine; break;
            case TextStyle::H1: rh = m.h1Line; break;
            case TextStyle::H2: rh = m.h2Line; break;
            case TextStyle::H3: rh = m.h3Line; break;
            default: rh = m.bodyLine; break;
        }
        if (rh > h) h = rh;
    }
    return static_cast<int>(h + 0.5f);
}

class Wrapper {
public:
    Wrapper(const TextMetrics& m) : m_(m) {}

    void wrapParagraph(const RunList& runs, int maxWidth, int indent, const RunList& prefix,
                       int spaceBeforeFirst, bool quote, std::vector<TextLine>& out) {
        const int avail = maxWidth - indent;
        if (avail < 40) return;
        std::vector<Token> tokens = tokenize(runs);
        RunList cur;
        float curWidth = 0.0f;
        bool first = true;
        int spaceBefore = spaceBeforeFirst;
        const int firstIndent = prefix.empty() ? indent : 0;
        auto spaceW = [&](TextStyle st) { return m_.measure(st, " "); };

        auto emit = [&]() {
            TextLine line;
            line.runs = cur;
            line.indent = first ? firstIndent : indent;
            line.spaceBefore = spaceBefore;
            line.lineHeight = lineHeightFor(cur, m_);
            line.quote = quote;
            out.push_back(std::move(line));
            cur.clear();
            curWidth = 0.0f;
            spaceBefore = 0;
            first = false;
        };

        if (tokens.empty()) {
            if (!prefix.empty()) {
                cur = prefix;
                emit();
            }
            return;
        }
        if (!prefix.empty()) {
            cur = prefix;
            curWidth = runsWidth(prefix, m_);
        }
        bool hasWords = false;
        for (const auto& tok : tokens) {
            float w = m_.measure(tok.style, tok.text);
            float sp = (hasWords && tok.spaceBefore) ? spaceW(tok.style) : 0.0f;
            if (hasWords && curWidth + sp + w > avail) {
                emit();
                sp = 0.0f;
            }
            if (w > avail && !hasWords) {
                // Very long word: split by codepoints.
                std::vector<std::string> chunks = splitTokenByWidth(tok.text, tok.style, static_cast<float>(avail), m_);
                for (size_t ci = 0; ci < chunks.size(); ++ci) {
                    float cw = m_.measure(tok.style, chunks[ci]);
                    if (hasWords && curWidth + cw > avail) emit();
                    appendRun(cur, chunks[ci], tok.style);
                    curWidth += cw;
                    hasWords = true;
                }
                continue;
            }
            if (hasWords && tok.spaceBefore) {
                appendRun(cur, " ", tok.style);
                curWidth += sp;
            }
            appendRun(cur, tok.text, tok.style);
            curWidth += w;
            hasWords = true;
        }
        if (!cur.empty()) emit();
    }

    void wrapCodeLine(const std::string& raw, int maxWidth, std::vector<TextLine>& out,
                      int spaceBeforeFirst, bool& first, bool& lastKnown) {
        const int avail = maxWidth - 16;
        std::string remaining = raw;
        if (remaining.empty()) {
            TextLine line;
            appendRun(line.runs, " ", TextStyle::Code);
            line.spaceBefore = first ? spaceBeforeFirst : 0;
            line.lineHeight = lineHeightFor(line.runs, m_);
            line.code = true;
            line.codeFirst = first;
            out.push_back(std::move(line));
            first = false;
            lastKnown = false;
            return;
        }
        bool firstChunk = true;
        while (!remaining.empty()) {
            std::string chunk;
            size_t i = 0;
            while (i < remaining.size()) {
                size_t len = utf8SeqLen(remaining, i);
                std::string next = chunk + remaining.substr(i, len);
                if (!chunk.empty() && m_.measure(TextStyle::Code, next) > avail) break;
                chunk = next;
                i += len;
            }
            if (chunk.empty()) break;
            TextLine line;
            appendRun(line.runs, chunk, TextStyle::Code);
            line.spaceBefore = (first && firstChunk) ? spaceBeforeFirst : 0;
            line.lineHeight = lineHeightFor(line.runs, m_);
            line.code = true;
            line.codeFirst = first && firstChunk;
            out.push_back(std::move(line));
            remaining.erase(0, chunk.size());
            firstChunk = false;
            first = false;
            lastKnown = false;
        }
    }

private:
    const TextMetrics& m_;
};

std::string stripLeadingSpaces(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}

}  // namespace

std::vector<TextLine> layoutMarkdown(const std::string& text, int maxWidth, const TextMetrics& metrics) {
    std::vector<TextLine> out;
    if (maxWidth < 80) return out;
    Wrapper w(metrics);

    // Split source in lines.
    std::vector<std::string> src;
    {
        size_t start = 0;
        while (start <= text.size()) {
            size_t nl = text.find('\n', start);
            std::string l = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
            if (!l.empty() && l.back() == '\r') l.pop_back();
            src.push_back(l);
            if (nl == std::string::npos) break;
            start = nl + 1;
        }
    }

    bool inCode = false;
    bool codeFirst = false;
    int pendingSpace = 0;
    bool anyBlock = false;
    bool prevWasListItem = false;
    int prevListIndent = 0;
    int codeSpaceBefore = 0;

    enum class Kind { None, Paragraph, ListItem, Heading, Code, Quote, Divider };
    Kind prevKind = Kind::None;
    bool paragraphOpen = false;

    auto closeCodeBlock = [&]() {
        if (!out.empty() && out.back().code) out.back().codeLast = true;
        inCode = false;
        codeFirst = false;
        prevKind = Kind::Code;
        pendingSpace = 12;
    };

    for (size_t idx = 0; idx < src.size(); ++idx) {
        std::string raw = src[idx];
        std::string rstripped = trimRight(raw);
        std::string lead = stripLeadingSpaces(rstripped);

        // Fenced code blocks.
        if (startsWith(trim(rstripped), "```")) {
            if (!inCode) {
                inCode = true;
                codeFirst = true;
                codeSpaceBefore = anyBlock ? 10 : 0;
                paragraphOpen = false;
                prevWasListItem = false;
            } else {
                closeCodeBlock();
                anyBlock = true;
            }
            continue;
        }
        if (inCode) {
            int sb = codeFirst ? codeSpaceBefore : 0;
            bool first = codeFirst;
            bool dummy = false;
            w.wrapCodeLine(rstripped, maxWidth, out, sb, first, dummy);
            codeFirst = first;
            anyBlock = true;
            prevKind = Kind::Code;
            continue;
        }

        if (trim(rstripped).empty()) {
            paragraphOpen = false;
            prevWasListItem = false;
            pendingSpace = 12;
            continue;
        }

        // Horizontal rule.
        std::string t = trim(rstripped);
        bool isRule = t.size() >= 3;
        if (isRule) {
            char c0 = t[0];
            if (c0 == '-' || c0 == '*' || c0 == '_') {
                for (char ch : t) {
                    if (ch != c0 && ch != ' ') { isRule = false; break; }
                }
                if (isRule && t[0] == '_' && t.size() < 3) isRule = false;
            } else {
                isRule = false;
            }
        }
        if (isRule) {
            TextLine line;
            line.divider = true;
            line.lineHeight = 17;
            line.spaceBefore = anyBlock ? 14 : 0;
            out.push_back(std::move(line));
            anyBlock = true;
            paragraphOpen = false;
            prevWasListItem = false;
            prevKind = Kind::Divider;
            pendingSpace = 14;
            continue;
        }

        // Headings.
        int headingLevel = 0;
        if (lead[0] == '#') {
            size_t h = 0;
            while (h < lead.size() && lead[h] == '#') ++h;
            if (h >= 1 && h <= 3 && h < lead.size() && lead[h] == ' ') {
                headingLevel = static_cast<int>(h);
            }
        }
        if (headingLevel > 0) {
            TextStyle hs = headingLevel == 1 ? TextStyle::H1 : (headingLevel == 2 ? TextStyle::H2 : TextStyle::H3);
            std::string textPart = trim(lead.substr(static_cast<size_t>(headingLevel) + 1));
            // Remove trailing closing hashes.
            while (!textPart.empty() && textPart.back() == '#') textPart.pop_back();
            textPart = trim(textPart);
            RunList runs;
            appendRun(runs, textPart, hs);
            int sb = pendingSpace;
            int defaultSp = headingLevel == 1 ? 18 : (headingLevel == 2 ? 14 : 12);
            if (anyBlock && sb < defaultSp) sb = defaultSp;
            if (!anyBlock) sb = 0;
            size_t before = out.size();
            w.wrapParagraph(runs, maxWidth, 0, RunList{}, sb, false, out);
            if (out.size() > before) {
                for (size_t k = before; k < out.size(); ++k) {
                    // Mark heading lines with style already in runs; keep colors by style.
                    for (auto& r : out[k].runs) {
                        if (r.style == TextStyle::Regular) r.style = hs;
                    }
                }
            }
            anyBlock = true;
            paragraphOpen = false;
            prevWasListItem = false;
            prevKind = Kind::Heading;
            pendingSpace = headingLevel == 1 ? 14 : 10;
            continue;
        }

        // Blockquote.
        if (!lead.empty() && lead[0] == '>') {
            std::string quoteText = lead.substr(1);
            if (!quoteText.empty() && quoteText[0] == ' ') quoteText.erase(0, 1);
            RunList runs = parseInline(quoteText);
            int sb = pendingSpace;
            if (anyBlock && prevKind != Kind::Quote && sb < 8) sb = 8;
            if (!anyBlock) sb = 0;
            size_t before = out.size();
            w.wrapParagraph(runs, maxWidth, 14, RunList{}, sb, true, out);
            for (size_t k = before; k < out.size(); ++k) out[k].quote = true;
            anyBlock = true;
            paragraphOpen = true;
            prevWasListItem = false;
            prevKind = Kind::Quote;
            pendingSpace = 0;
            continue;
        }

        // List items.
        bool bullet = false;
        int orderedNum = -1;
        std::string itemText;
        {
            std::string l = lead;
            if (l.size() >= 2 && (l[0] == '-' || l[0] == '*' || l[0] == '+') && (l[1] == ' ' || l[1] == '\t')) {
                bullet = true;
                itemText = trim(l.substr(2));
            } else if (!l.empty() && l[0] >= '0' && l[0] <= '9') {
                size_t d = 0;
                while (d < l.size() && l[d] >= '0' && l[d] <= '9') ++d;
                if (d < l.size() && (l[d] == '.' || l[d] == ')') && d + 1 < l.size() && l[d + 1] == ' ') {
                    orderedNum = std::atoi(l.substr(0, d).c_str());
                    itemText = trim(l.substr(d + 2));
                }
            }
        }
        if (bullet || orderedNum >= 0) {
            std::string prefixText = bullet ? "•  " : (std::to_string(orderedNum) + ".  ");
            RunList prefix;
            appendRun(prefix, prefixText, TextStyle::Bold);
            int indent = static_cast<int>(metrics.measure(TextStyle::Bold, prefixText) + 0.5f) + 6;
            RunList runs = parseInline(itemText);
            int sb = (prevWasListItem && prevListIndent == indent) ? 5 : 9;
            if (!anyBlock) sb = 0;
            w.wrapParagraph(runs, maxWidth, indent, prefix, sb, false, out);
            anyBlock = true;
            paragraphOpen = true;
            prevWasListItem = true;
            prevListIndent = indent;
            prevKind = Kind::ListItem;
            pendingSpace = 0;
            continue;
        }

        // Regular paragraph line.
        RunList runs = parseInline(rstripped);
        int sb = pendingSpace;
        if (anyBlock && prevKind != Kind::ListItem && prevKind != Kind::Paragraph && sb < 10) sb = 10;
        if (!anyBlock) sb = 0;
        w.wrapParagraph(runs, maxWidth, 0, RunList{}, sb, false, out);
        anyBlock = true;
        paragraphOpen = true;
        prevWasListItem = false;
        prevKind = Kind::Paragraph;
        pendingSpace = 0;
    }
    if (inCode) {
        closeCodeBlock();
    }
    (void)paragraphOpen;
    return out;
}

}  // namespace core
