// Minimal JSON value, parser and serializer used by nxChatGPT.
// Portable C++17: no exceptions, no RTTI, no external dependencies.
#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace core {

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };
    using Array = std::vector<Json>;
    using Object = std::vector<std::pair<std::string, Json>>;

    Json() = default;
    explicit Json(bool b) : type_(Type::Bool), bool_(b) {}
    explicit Json(double n) : type_(Type::Number), number_(n) {}
    explicit Json(int n) : type_(Type::Number), number_(static_cast<double>(n)) {}
    explicit Json(long long n) : type_(Type::Number), number_(static_cast<double>(n)) {}
    explicit Json(const std::string& s) : type_(Type::String), string_(s) {}
    explicit Json(std::string&& s) : type_(Type::String), string_(std::move(s)) {}
    explicit Json(const char* s) : type_(Type::String), string_(s ? s : "") {}

    static Json array();
    static Json object();
    static Json string(std::string s) { return Json(std::move(s)); }
    static Json number(double n) { return Json(n); }
    static Json integer(long long n) { return Json(n); }
    static Json boolean(bool b) { return Json(b); }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool asBool(bool fallback = false) const { return type_ == Type::Bool ? bool_ : fallback; }
    double asNumber(double fallback = 0.0) const { return type_ == Type::Number ? number_ : fallback; }
    long long asInt(long long fallback = 0) const {
        return type_ == Type::Number ? static_cast<long long>(number_) : fallback;
    }
    const std::string& asString() const;
    std::string asStringOr(const std::string& fallback) const {
        return type_ == Type::String ? string_ : fallback;
    }

    size_t size() const;
    const Json& at(size_t index) const;
    const Json* find(const std::string& key) const;
    Json* find(const std::string& key);
    const Json& operator[](const std::string& key) const;
    Json& operator[](const std::string& key);
    const Array& items() const { return array_; }
    const Object& members() const { return object_; }

    // Object mutation: replaces an existing key or appends it.
    void set(const std::string& key, Json value);
    void push(Json value);

    std::string dump() const;
    static bool parse(const std::string& text, Json& out, std::string* error = nullptr);

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    Array array_;
    Object object_;

    void dumpTo(std::string& out) const;
};

std::string jsonEscape(const std::string& s);

}  // namespace core
