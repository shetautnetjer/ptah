#include "adi/json.hpp"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace adi {

namespace {

void escape_string(std::string& out, std::string_view s) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[7];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

class Parser {
public:
    explicit Parser(std::string_view src) : src_(src) {}

    std::optional<JsonValue> parse_root(std::string* err) {
        skip_ws();
        auto val = parse_value(err);
        if (!val.has_value()) return std::nullopt;
        skip_ws();
        if (pos_ != src_.size()) {
            set_err(err, "trailing characters after JSON value");
            return std::nullopt;
        }
        return val;
    }

private:
    std::string_view src_;
    std::size_t pos_{0};

    void skip_ws() noexcept {
        while (pos_ < src_.size()) {
            const char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    static void set_err(std::string* err, std::string_view msg) {
        if (err) *err = std::string(msg);
    }

    std::optional<JsonValue> parse_value(std::string* err) {
        skip_ws();
        if (pos_ >= src_.size()) {
            set_err(err, "unexpected end of input");
            return std::nullopt;
        }
        const char c = src_[pos_];
        if (c == 'n') return parse_literal("null", JsonValue(nullptr), err);
        if (c == 't') return parse_literal("true", JsonValue(true), err);
        if (c == 'f') return parse_literal("false", JsonValue(false), err);
        if (c == '"') {
            auto s = parse_string(err);
            if (!s) return std::nullopt;
            return JsonValue(std::move(*s));
        }
        if (c == '[') return parse_array(err);
        if (c == '{') return parse_object(err);
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parse_number(err);
        set_err(err, "unexpected character in JSON");
        return std::nullopt;
    }

    std::optional<JsonValue> parse_literal(std::string_view lit, JsonValue val, std::string* err) {
        if (src_.substr(pos_, lit.size()) == lit) {
            pos_ += lit.size();
            return val;
        }
        set_err(err, "invalid literal");
        return std::nullopt;
    }

    std::optional<std::string> parse_string(std::string* err) {
        if (pos_ >= src_.size() || src_[pos_] != '"') {
            set_err(err, "expected '\"'");
            return std::nullopt;
        }
        ++pos_;
        std::string out;
        while (pos_ < src_.size()) {
            const char c = src_[pos_++];
            if (c == '"') return out;
            if (c == '\\') {
                if (pos_ >= src_.size()) {
                    set_err(err, "unterminated escape");
                    return std::nullopt;
                }
                const char e = src_[pos_++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if (pos_ + 4 > src_.size()) {
                            set_err(err, "invalid unicode escape");
                            return std::nullopt;
                        }
                        unsigned code = 0;
                        const auto res = std::from_chars(src_.data() + pos_, src_.data() + pos_ + 4, code, 16);
                        if (res.ec != std::errc{} || res.ptr != src_.data() + pos_ + 4) {
                            set_err(err, "invalid unicode hex");
                            return std::nullopt;
                        }
                        pos_ += 4;
                        if (code >= 0xD800 && code <= 0xDBFF && pos_ + 6 <= src_.size() &&
                            src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                            unsigned low_surr = 0;
                            const auto res_low = std::from_chars(src_.data() + pos_ + 2, src_.data() + pos_ + 6, low_surr, 16);
                            if (res_low.ec == std::errc{} && res_low.ptr == src_.data() + pos_ + 6 &&
                                low_surr >= 0xDC00 && low_surr <= 0xDFFF) {
                                pos_ += 6;
                                const unsigned cp = 0x10000u + (((code - 0xD800u) << 10) | (low_surr - 0xDC00u));
                                out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
                                out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                                out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                                break;
                            }
                        }
                        if (code >= 0xD800 && code <= 0xDFFF) {
                            // Unpaired UTF-16 surrogate: emit UTF-8 U+FFFD replacement character.
                            out += "\xEF\xBF\xBD";
                        } else if (code <= 0x7F) {
                            out.push_back(static_cast<char>(code));
                        } else if (code <= 0x7FF) {
                            out.push_back(static_cast<char>(0xC0 | (code >> 6)));
                            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                        } else {
                            out.push_back(static_cast<char>(0xE0 | (code >> 12)));
                            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                        }
                        break;
                    }
                    default:
                        set_err(err, "unknown escape sequence");
                        return std::nullopt;
                }
            } else {
                out.push_back(c);
            }
        }
        set_err(err, "unterminated string");
        return std::nullopt;
    }

    std::optional<JsonValue> parse_number(std::string* err) {
        const std::size_t start = pos_;
        if (src_[pos_] == '-') ++pos_;
        bool is_float = false;
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            is_float = true;
            ++pos_;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            is_float = true;
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }

        const std::string_view token = src_.substr(start, pos_ - start);
        if (!is_float) {
            std::int64_t ival = 0;
            const auto res = std::from_chars(token.data(), token.data() + token.size(), ival);
            if (res.ec == std::errc{} && res.ptr == token.data() + token.size()) {
                return JsonValue(ival);
            }
        }
        double dval = 0.0;
        const auto res = std::from_chars(token.data(), token.data() + token.size(), dval);
        if (res.ec == std::errc{} && res.ptr == token.data() + token.size() && std::isfinite(dval)) {
            return JsonValue(dval);
        }
        set_err(err, "invalid number");
        return std::nullopt;
    }

// GCC 13 -O3 emits a false-positive -Wmaybe-uninitialized when inlining
// std::variant<..., JsonArray, JsonObject> moves into std::optional<JsonValue>.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif

    std::optional<JsonValue> parse_array(std::string* err) {
        ++pos_;  // '['
        JsonArray arr;
        skip_ws();
        if (pos_ < src_.size() && src_[pos_] == ']') {
            ++pos_;
            return std::optional<JsonValue>(std::in_place, std::move(arr));
        }
        while (true) {
            auto elem = parse_value(err);
            if (!elem) return std::nullopt;
            arr.push_back(std::move(*elem));
            skip_ws();
            if (pos_ >= src_.size()) {
                set_err(err, "unterminated array");
                return std::nullopt;
            }
            if (src_[pos_] == ']') {
                ++pos_;
                return std::optional<JsonValue>(std::in_place, std::move(arr));
            }
            if (src_[pos_] != ',') {
                set_err(err, "expected ',' or ']' in array");
                return std::nullopt;
            }
            ++pos_;
        }
    }

    std::optional<JsonValue> parse_object(std::string* err) {
        ++pos_;  // '{'
        JsonObject obj;
        skip_ws();
        if (pos_ < src_.size() && src_[pos_] == '}') {
            ++pos_;
            return std::optional<JsonValue>(std::in_place, std::move(obj));
        }
        while (true) {
            skip_ws();
            auto key = parse_string(err);
            if (!key) return std::nullopt;
            skip_ws();
            if (pos_ >= src_.size() || src_[pos_] != ':') {
                set_err(err, "expected ':' after object key");
                return std::nullopt;
            }
            ++pos_;
            auto val = parse_value(err);
            if (!val) return std::nullopt;
            obj.insert_or_assign(std::move(*key), std::move(*val));
            skip_ws();
            if (pos_ >= src_.size()) {
                set_err(err, "unterminated object");
                return std::nullopt;
            }
            if (src_[pos_] == '}') {
                ++pos_;
                return std::optional<JsonValue>(std::in_place, std::move(obj));
            }
            if (src_[pos_] != ',') {
                set_err(err, "expected ',' or '}' in object");
                return std::nullopt;
            }
            ++pos_;
        }
    }

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
};

void dump_impl(const JsonValue& v, std::string& out, bool pretty, int indent) {
    if (v.is_null()) {
        out += "null";
    } else if (const auto b = v.as_bool()) {
        out += (*b ? "true" : "false");
    } else if (const auto i = v.as_int()) {
        out += std::to_string(*i);
    } else if (v.is_double()) {
        const double d = *v.as_double();
        if (!std::isfinite(d)) {
            out += "null";
        } else {
            std::ostringstream oss;
            oss << d;
            out += oss.str();
        }
    } else if (const auto* s = v.as_string()) {
        escape_string(out, *s);
    } else if (const auto* arr = v.as_array()) {
        if (arr->empty()) {
            out += "[]";
            return;
        }
        out.push_back('[');
        for (std::size_t idx = 0; idx < arr->size(); ++idx) {
            if (idx > 0) out.push_back(',');
            if (pretty) {
                out.push_back('\n');
                out.append(static_cast<std::size_t>(indent + 2), ' ');
            }
            dump_impl((*arr)[idx], out, pretty, indent + 2);
        }
        if (pretty) {
            out.push_back('\n');
            out.append(static_cast<std::size_t>(indent), ' ');
        }
        out.push_back(']');
    } else if (const auto* obj = v.as_object()) {
        if (obj->empty()) {
            out += "{}";
            return;
        }
        out.push_back('{');
        bool first = true;
        for (const auto& [k, val] : *obj) {
            if (!first) out.push_back(',');
            first = false;
            if (pretty) {
                out.push_back('\n');
                out.append(static_cast<std::size_t>(indent + 2), ' ');
            }
            escape_string(out, k);
            out += (pretty ? ": " : ":");
            dump_impl(val, out, pretty, indent + 2);
        }
        if (pretty) {
            out.push_back('\n');
            out.append(static_cast<std::size_t>(indent), ' ');
        }
        out.push_back('}');
    }
}

}  // namespace

const JsonValue* JsonValue::get(std::string_view key) const noexcept {
    const auto* obj = as_object();
    if (!obj) return nullptr;
    const auto it = obj->find(std::string(key));
    return it == obj->end() ? nullptr : &it->second;
}

std::string JsonValue::get_string(std::string_view key, std::string_view fallback) const {
    if (const auto* v = get(key)) {
        if (const auto* s = v->as_string()) return *s;
    }
    return std::string(fallback);
}

bool JsonValue::get_bool(std::string_view key, bool fallback) const noexcept {
    if (const auto* v = get(key)) {
        if (const auto b = v->as_bool()) return *b;
    }
    return fallback;
}

std::int64_t JsonValue::get_int(std::string_view key, std::int64_t fallback) const noexcept {
    if (const auto* v = get(key)) {
        if (const auto i = v->as_int()) return *i;
    }
    return fallback;
}

double JsonValue::get_double(std::string_view key, double fallback) const noexcept {
    if (const auto* v = get(key)) {
        if (const auto d = v->as_double()) return *d;
    }
    return fallback;
}

std::string JsonValue::dump(bool pretty, int indent) const {
    std::string out;
    dump_impl(*this, out, pretty, indent);
    return out;
}

std::optional<JsonValue> JsonValue::parse(std::string_view input, std::string* error_out) {
    Parser p(input);
    return p.parse_root(error_out);
}

}  // namespace adi
