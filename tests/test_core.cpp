// Host unit tests for the portable core of nxChatGPT.
// Build: g++ -std=c++17 -Wall -Wextra -I source tests/test_core.cpp source/core/json.cpp source/core/core.cpp -o tests/test_core
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/core.hpp"
#include "core/json.hpp"

using namespace core;

static int g_failures = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

static TextMetrics fakeMetrics() {
    TextMetrics m;
    m.measure = [](TextStyle st, const std::string& text) -> float {
        float perChar = 10.0f;
        if (st == TextStyle::Bold) perChar = 10.5f;
        if (st == TextStyle::Code) perChar = 9.0f;
        if (st == TextStyle::H1) perChar = 14.0f;
        return static_cast<float>(utf8CodepointCount(text)) * perChar;
    };
    m.bodyLine = 30.0f;
    m.codeLine = 28.0f;
    m.h1Line = 44.0f;
    m.h2Line = 38.0f;
    m.h3Line = 34.0f;
    return m;
}

static void testJson() {
    Json j;
    std::string err;
    CHECK(Json::parse("{\"a\":1,\"b\":[true,false,null,\"x\\n\\\"y\\\"\"],\"c\":{\"d\":-2.5e2}}", j, &err));
    CHECK(j["a"].asInt() == 1);
    CHECK(j["b"].size() == 4);
    CHECK(j["b"].at(0).asBool() == true);
    CHECK(j["b"].at(1).asBool() == false);
    CHECK(j["b"].at(2).isNull());
    CHECK(j["b"].at(3).asString() == "x\n\"y\"");
    CHECK(j["c"]["d"].asNumber() == -250.0);

    // Unicode escapes, including a surrogate pair (U+1F600).
    CHECK(Json::parse("\"caf\\u00e9 \\ud83d\\ude00\"", j, &err));
    CHECK(j.asString() == "caf\xC3\xA9 \xF0\x9F\x98\x80");

    // Round trip with escaping.
    Json obj = Json::object();
    obj.set("text", Json::string("line1\nline2\t\"quote\"\\end"));
    obj.set("n", Json::integer(42));
    obj.set("arr", Json::array());
    obj["arr"].push(Json::string("é"));
    std::string dumped = obj.dump();
    Json back;
    CHECK(Json::parse(dumped, back, &err));
    CHECK(back["text"].asString() == "line1\nline2\t\"quote\"\\end");
    CHECK(back["n"].asInt() == 42);
    CHECK(back["arr"].at(0).asString() == "é");

    // Invalid inputs.
    CHECK(!Json::parse("{", j, &err));
    CHECK(!Json::parse("[1,]", j, &err));
    CHECK(!Json::parse("{\"a\":1} trailing", j, &err));
    CHECK(!Json::parse("01", j, &err));
    CHECK(!Json::parse("\"unterminated", j, &err));
    CHECK(!Json::parse("", j, &err));

    // Missing keys return null.
    CHECK(j.find("missing") == nullptr);
    CHECK(j["missing"].isNull());
}

static void testStrings() {
    CHECK(trim("  hello \n") == "hello");
    CHECK(trimRight("abc  \n") == "abc");
    CHECK(toLowerAscii("AbC") == "abc");
    CHECK(startsWith("https://x", "https://"));
    CHECK(replaceAll("a**b**c", "**", "") == "abc");
    CHECK(maskSecret("").find("Non") != std::string::npos);
    CHECK(maskSecret("sk-1234567890abcd").substr(maskSecret("sk-1234567890abcd").size() - 4) == "abcd");
    CHECK(maskSecret("sk-1234").find("sk-1") == std::string::npos);

    CHECK(truncateUtf8("héllo", 4) == "h…");
    CHECK(truncateUtf8("abc", 10) == "abc");
    CHECK(utf8CodepointCount("héllo") == 5);
    CHECK(utf8CodepointCount("😀a") == 2);

    CHECK(makeTitle("  # Bonjour   le   monde  \nSuite") == "Bonjour le monde");
    std::string longMsg(120, 'a');
    std::string t = makeTitle(longMsg, 10);
    CHECK(utf8CodepointCount(t) == 11);  // 10 chars + ellipsis
    CHECK(t.substr(t.size() - 3) == "…");
    CHECK(makeTitle("   ") == "Nouvelle conversation");

    int64_t ts = 1700000000;
    CHECK(!formatLocalTime(ts, "%d/%m/%Y").empty());
    CHECK(formatLocalTime(ts, "%Y").size() == 4);
}

static void testApiUrlAndRequest() {
    CHECK(chatCompletionsUrl("https://api.openai.com/v1") == "https://api.openai.com/v1/chat/completions");
    CHECK(chatCompletionsUrl("https://api.openai.com/v1///") == "https://api.openai.com/v1/chat/completions");
    CHECK(chatCompletionsUrl(" https://openrouter.ai/api/v1 ") == "https://openrouter.ai/api/v1/chat/completions");
    CHECK(chatCompletionsUrl("https://example.com/v1/chat/completions") == "https://example.com/v1/chat/completions");
    CHECK(chatCompletionsUrl("ftp://example.com") == "");
    CHECK(chatCompletionsUrl("") == "");

    Config cfg;
    cfg.model = "gpt-6.1-terra";
    cfg.system_prompt = "Be brief.";
    std::vector<Message> hist;
    hist.push_back(Message{Role::User, "Hello", 1});
    hist.push_back(Message{Role::Assistant, "Hi!", 2});
    hist.push_back(Message{Role::User, "How are you?", 3});
    std::string body = buildChatRequestJson(cfg, hist);
    Json j;
    std::string err;
    CHECK(Json::parse(body, j, &err));
    CHECK(j["model"].asString() == "gpt-6.1-terra");
    CHECK(j["stream"].asBool() == false);
    CHECK(j["messages"].size() == 4);
    CHECK(j["messages"].at(0)["role"].asString() == "system");
    CHECK(j["messages"].at(0)["content"].asString() == "Be brief.");
    CHECK(j["messages"].at(1)["role"].asString() == "user");
    CHECK(j["messages"].at(2)["role"].asString() == "assistant");
    CHECK(j["messages"].at(3)["content"].asString() == "How are you?");
    CHECK(j.find("temperature") == nullptr);
    CHECK(j.find("max_tokens") == nullptr);

    // Empty system prompt is omitted.
    cfg.system_prompt = "   ";
    CHECK(Json::parse(buildChatRequestJson(cfg, hist), j, &err));
    CHECK(j["messages"].size() == 3);

    // Long history is trimmed and starts with a user message.
    std::vector<Message> big;
    for (int i = 0; i < 100; ++i) {
        big.push_back(Message{i % 2 == 0 ? Role::User : Role::Assistant, std::string(4000, 'x'), i});
    }
    CHECK(Json::parse(buildChatRequestJson(cfg, big), j, &err));
    CHECK(j["messages"].size() <= 61);
    CHECK(j["messages"].at(0)["role"].asString() == "user");
    CHECK(j["messages"].at(j["messages"].size() - 1)["role"].asString() == "assistant");

    // Escaping in content.
    std::vector<Message> quotes;
    quotes.push_back(Message{Role::User, "He said \"hi\"\n\\done", 1});
    CHECK(Json::parse(buildChatRequestJson(cfg, quotes), j, &err));
    CHECK(j["messages"].at(0)["content"].asString() == "He said \"hi\"\n\\done");
}

static void testApiResponse() {
    // Standard response.
    std::string okBody = R"({"id":"x","choices":[{"index":0,"message":{"role":"assistant","content":"Bonjour !"},"finish_reason":"stop"}]})";
    CompletionResult r = parseChatResponse(200, okBody, "", true);
    CHECK(r.ok);
    CHECK(r.content == "Bonjour !");
    CHECK(r.httpStatus == 200);

    // Content as array of parts.
    std::string partsBody = R"({"choices":[{"message":{"content":[{"type":"text","text":"A"},{"type":"text","text":"B"}]}}]})";
    r = parseChatResponse(200, partsBody, "", true);
    CHECK(r.ok && r.content == "AB");

    // Legacy choices[0].text.
    r = parseChatResponse(200, R"({"choices":[{"text":" legacy "}]})", "", true);
    CHECK(r.ok && r.content == "legacy");

    // Empty response.
    r = parseChatResponse(200, R"({"choices":[{"message":{"content":""}}]})", "", true);
    CHECK(!r.ok && !r.error.empty());

    // Content filter.
    r = parseChatResponse(200, R"({"choices":[{"message":{"content":null},"finish_reason":"content_filter"}]})", "", true);
    CHECK(!r.ok && r.error.find("filtre") != std::string::npos);

    // Refusal fallback.
    r = parseChatResponse(200, R"({"choices":[{"message":{"content":null,"refusal":"Je ne peux pas."}}]})", "", true);
    CHECK(r.ok && r.content == "Je ne peux pas.");

    // 401 with API detail.
    r = parseChatResponse(401, R"({"error":{"message":"Incorrect API key provided","type":"invalid_request_error"}})", "", true);
    CHECK(!r.ok);
    CHECK(r.httpStatus == 401);
    CHECK(r.error.find("401") != std::string::npos);
    CHECK(r.error.find("Incorrect API key provided") != std::string::npos);

    // 429.
    r = parseChatResponse(429, R"({"error":{"message":"Rate limit reached"}})", "", true);
    CHECK(!r.ok && r.error.find("429") != std::string::npos && r.error.find("Rate limit reached") != std::string::npos);

    // 500 with non-JSON body.
    r = parseChatResponse(503, "<html>Service Unavailable</html>", "", true);
    CHECK(!r.ok && r.error.find("503") != std::string::npos);

    // Invalid JSON with 200.
    r = parseChatResponse(200, "not json", "", true);
    CHECK(!r.ok && r.error.find("illisible") != std::string::npos);

    // Transport failure.
    r = parseChatResponse(0, "", "Réseau : connexion impossible.", false);
    CHECK(!r.ok && r.error == "Réseau : connexion impossible.");

    // Error payload with HTTP 200.
    r = parseChatResponse(200, R"({"error":{"message":"Something failed"}})", "", true);
    CHECK(!r.ok && r.error.find("Something failed") != std::string::npos);

    // Curl error mapping.
    CHECK(describeCurlError(6).find("résoudre") != std::string::npos);
    CHECK(describeCurlError(28).find("délai") != std::string::npos);
    CHECK(describeCurlError(999).find("999") != std::string::npos);
}

static std::string tempDir() {
    char tmpl[] = "/tmp/nxchatgpt-test-XXXXXX";
    char* d = mkdtemp(tmpl);
    return d ? std::string(d) : std::string("/tmp");
}

static void testStorage() {
    std::string dir = tempDir();
    Config cfg;
    std::string err;
    // Missing files -> defaults, no error.
    CHECK(loadConfig(dir, cfg, &err));
    CHECK(cfg.base_url == "https://api.openai.com/v1");
    CHECK(cfg.model == "gpt-6.1-terra");
    CHECK(cfg.text_scale == 100);
    CHECK(cfg.api_key.empty());

    cfg.api_key = "sk-test-key";
    cfg.base_url = "https://example.org/v1";
    cfg.model = "custom-model";
    cfg.system_prompt = "Ligne 1\nLigne 2 — accents éàç";
    cfg.text_scale = 115;
    CHECK(saveConfig(dir, cfg, &err));
    Config loaded;
    CHECK(loadConfig(dir, loaded, &err));
    CHECK(loaded.api_key == "sk-test-key");
    CHECK(loaded.base_url == "https://example.org/v1");
    CHECK(loaded.model == "custom-model");
    CHECK(loaded.system_prompt == cfg.system_prompt);
    CHECK(loaded.text_scale == 115);

    // Corrupt config.
    FILE* f = std::fopen((dir + "/config.json").c_str(), "wb");
    std::fputs("{broken", f);
    std::fclose(f);
    Config bad;
    CHECK(!loadConfig(dir, bad, &err));

    // Conversations round trip.
    std::vector<Conversation> list;
    Conversation c1;
    c1.id = "c1";
    c1.title = "Titre « spécial » 😀";
    c1.created_at = 100;
    c1.updated_at = 200;
    c1.messages.push_back(Message{Role::User, "Question\nmulti-ligne", 101});
    c1.messages.push_back(Message{Role::Assistant, "Réponse avec `code` et **gras**", 102});
    list.push_back(c1);
    Conversation c2;
    c2.id = "c2";
    c2.title = "Deuxième";
    c2.created_at = 300;
    c2.updated_at = 300;
    list.push_back(c2);

    CHECK(saveConversations(dir, list, "c2", &err));
    std::vector<Conversation> loadedList;
    std::string active;
    CHECK(loadConversations(dir, loadedList, active, &err));
    CHECK(loadedList.size() == 2);
    CHECK(active == "c2");
    CHECK(loadedList[0].id == "c1");
    CHECK(loadedList[0].title == c1.title);
    CHECK(loadedList[0].messages.size() == 2);
    CHECK(loadedList[0].messages[0].role == Role::User);
    CHECK(loadedList[0].messages[0].content == "Question\nmulti-ligne");
    CHECK(loadedList[0].messages[1].role == Role::Assistant);
    CHECK(loadedList[0].updated_at == 200);
    CHECK(loadedList[1].messages.empty());

    // Active id not present -> cleared.
    CHECK(saveConversations(dir, list, "zzz", &err));
    CHECK(loadConversations(dir, loadedList, active, &err));
    CHECK(active.empty());

    // Missing conversations file.
    std::string emptyDir = tempDir();
    CHECK(loadConversations(emptyDir, loadedList, active, &err));
    CHECK(loadedList.empty() && active.empty());

    // Corrupt conversations file.
    f = std::fopen((dir + "/conversations.json").c_str(), "wb");
    std::fputs("[oops", f);
    std::fclose(f);
    CHECK(!loadConversations(dir, loadedList, active, &err));

    // JSON serializer sanity: valid JSON even with control characters.
    std::vector<Conversation> ctrl;
    Conversation cc;
    cc.id = "cc";
    cc.title = std::string("a\x01") + "b";
    cc.messages.push_back(Message{Role::User, std::string("x\x02y"), 1});
    ctrl.push_back(cc);
    Json j = conversationsToJson(ctrl, "cc");
    Json parsed;
    CHECK(Json::parse(j.dump(), parsed, &err));
    CHECK(parsed["conversations"].at(0)["messages"].at(0)["content"].asString() == std::string("x\x02y"));

    std::remove((dir + "/config.json").c_str());
    std::remove((dir + "/conversations.json").c_str());
    std::remove((dir + "/conversations.json.tmp").c_str());
    std::remove(dir.c_str());
    std::remove(emptyDir.c_str());
}

static bool hasRun(const std::vector<TextLine>& lines, TextStyle style, const std::string& needle) {
    for (const auto& ln : lines) {
        for (const auto& r : ln.runs) {
            if (r.style == style && r.text.find(needle) != std::string::npos) return true;
        }
    }
    return false;
}

static std::string allText(const std::vector<TextLine>& lines) {
    std::string s;
    for (const auto& ln : lines) {
        for (const auto& r : ln.runs) s += r.text;
        s += "\n";
    }
    return s;
}

static void testMarkdown() {
    TextMetrics m = fakeMetrics();

    // Empty.
    CHECK(layoutMarkdown("", 400, m).empty());

    // Paragraph wrap: 400 px / 10 px per char = 40 chars per line.
    std::string para(90, 'a');
    std::vector<TextLine> lines = layoutMarkdown(para, 400, m);
    CHECK(lines.size() == 3);
    CHECK(lines[0].lineHeight == 30);
    CHECK(allText(lines).size() == 93);
    for (const auto& ln : lines) {
        float w = 0;
        for (const auto& r : ln.runs) w += m.measure(r.style, r.text);
        CHECK(w <= 400.0f);
    }

    // Words wrap at spaces and are not cut.
    lines = layoutMarkdown("one two three four five six seven eight nine ten eleven twelve", 200, m);
    CHECK(lines.size() >= 3);
    CHECK(allText(lines).find("one two three") != std::string::npos);

    // Very long word is split.
    lines = layoutMarkdown(std::string(100, 'z'), 200, m);
    CHECK(lines.size() >= 5);

    // Inline styles.
    lines = layoutMarkdown("Voici du **gras**, de l'*italique* et du `code`.", 1000, m);
    CHECK(hasRun(lines, TextStyle::Bold, "gras"));
    CHECK(hasRun(lines, TextStyle::Italic, "italique"));
    CHECK(hasRun(lines, TextStyle::Code, "code"));
    CHECK(allText(lines).find("**") == std::string::npos);
    CHECK(allText(lines).find("`") == std::string::npos);

    // Unmatched markers stay literal.
    lines = layoutMarkdown("2 * 3 = 6 et snake_case", 1000, m);
    CHECK(allText(lines).find("2 * 3 = 6") != std::string::npos);

    // Headings.
    lines = layoutMarkdown("# Titre\n\n## Sous-titre\nTexte", 800, m);
    CHECK(hasRun(lines, TextStyle::H1, "Titre"));
    CHECK(hasRun(lines, TextStyle::H2, "Sous-titre"));
    CHECK(lines.size() >= 3);
    CHECK(lines[0].spaceBefore == 0);

    // Bullet list with prefix and indent.
    lines = layoutMarkdown("- Premier point\n- Deuxième point", 600, m);
    CHECK(lines.size() == 2);
    CHECK(lines[0].runs[0].text == "•  ");
    CHECK(lines[0].indent == 0);
    CHECK(lines[0].runs[1].text == "Premier point");
    CHECK(allText(lines).find("Deuxième point") != std::string::npos);

    // Ordered list.
    lines = layoutMarkdown("1. Un\n2. Deux", 600, m);
    CHECK(lines.size() == 2);
    CHECK(lines[0].runs[0].text == "1.  ");
    CHECK(lines[1].runs[0].text == "2.  ");

    // Long list item wraps: continuation lines are indented, first has prefix.
    lines = layoutMarkdown("- " + std::string(120, 'w'), 300, m);
    CHECK(lines.size() >= 3);
    CHECK(lines[0].indent == 0);
    CHECK(lines[1].indent > 0);
    CHECK(lines[1].runs[0].text.find("•") == std::string::npos);

    // Fenced code block.
    std::string md = "Avant\n```cpp\nint main() {\n  return 0;\n}\n```\nAprès";
    lines = layoutMarkdown(md, 800, m);
    int codeLines = 0;
    int firstIdx = -1, lastIdx = -1;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].code) {
            if (firstIdx < 0) firstIdx = static_cast<int>(i);
            lastIdx = static_cast<int>(i);
            ++codeLines;
        }
    }
    CHECK(codeLines == 3);
    CHECK(lines[firstIdx].codeFirst);
    CHECK(!lines[firstIdx].codeLast);
    CHECK(lines[lastIdx].codeLast);
    CHECK(hasRun(lines, TextStyle::Code, "int main() {"));
    CHECK(allText(lines).find("```") == std::string::npos);
    CHECK(allText(lines).find("Après") != std::string::npos);

    // Long code line wraps inside the block.
    lines = layoutMarkdown("```\n" + std::string(100, 'x') + "\n```", 200, m);
    CHECK(lines.size() >= 4);
    CHECK(lines.front().codeFirst && lines.back().codeLast);
    for (const auto& ln : lines) CHECK(ln.code);

    // Unterminated code fence still marks the last line.
    lines = layoutMarkdown("```\ncode", 400, m);
    CHECK(!lines.empty() && lines.back().codeLast);

    // Blockquote.
    lines = layoutMarkdown("> Une citation", 600, m);
    CHECK(lines.size() == 1);
    CHECK(lines[0].quote);
    CHECK(lines[0].indent == 14);

    // Horizontal rule.
    lines = layoutMarkdown("A\n\n---\n\nB", 600, m);
    bool divider = false;
    for (const auto& ln : lines) if (ln.divider) divider = true;
    CHECK(divider);

    // Accented text keeps valid UTF-8 and is not cut in the middle of a codepoint.
    lines = layoutMarkdown("Écrire un message élégant avec des accents : éèàçùœ", 200, m);
    std::string joined = allText(lines);
    CHECK(joined.find("Écrire") != std::string::npos);
    // Each produced line must be valid UTF-8 (no truncated sequence at end).
    for (const auto& ln : lines) {
        for (const auto& r : ln.runs) {
            const std::string& s = r.text;
            size_t i = 0;
            while (i < s.size()) {
                size_t len = utf8SeqLen(s, i);
                CHECK(len >= 1 && i + len <= s.size());
                i += len;
            }
        }
    }
}

int main() {
    testJson();
    testStrings();
    testApiUrlAndRequest();
    testApiResponse();
    testStorage();
    testMarkdown();
    if (g_failures == 0) {
        std::printf("All tests passed.\n");
        return 0;
    }
    std::printf("%d failure(s).\n", g_failures);
    return 1;
}
