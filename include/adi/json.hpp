#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace adi {

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue>;

struct JsonValue {
    using Variant = std::variant<std::nullptr_t, bool, std::int64_t, double, std::string, JsonArray, JsonObject>;

    Variant value{nullptr};

    JsonValue() = default;
    JsonValue(std::nullptr_t) : value(nullptr) {}
    JsonValue(bool b) : value(b) {}
    JsonValue(int i) : value(static_cast<std::int64_t>(i)) {}
    JsonValue(std::int64_t i) : value(i) {}
    JsonValue(std::uint64_t u) : value(static_cast<std::int64_t>(u)) {}
    JsonValue(double d) : value(d) {}
    JsonValue(const char* s) : value(std::string(s)) {}
    JsonValue(std::string s) : value(std::move(s)) {}
    JsonValue(JsonArray arr) : value(std::move(arr)) {}
    JsonValue(JsonObject obj) : value(std::move(obj)) {}

    [[nodiscard]] bool is_null() const noexcept { return std::holds_alternative<std::nullptr_t>(value); }
    [[nodiscard]] bool is_bool() const noexcept { return std::holds_alternative<bool>(value); }
    [[nodiscard]] bool is_int() const noexcept { return std::holds_alternative<std::int64_t>(value); }
    [[nodiscard]] bool is_double() const noexcept { return std::holds_alternative<double>(value); }
    [[nodiscard]] bool is_number() const noexcept { return is_int() || is_double(); }
    [[nodiscard]] bool is_string() const noexcept { return std::holds_alternative<std::string>(value); }
    [[nodiscard]] bool is_array() const noexcept { return std::holds_alternative<JsonArray>(value); }
    [[nodiscard]] bool is_object() const noexcept { return std::holds_alternative<JsonObject>(value); }

    [[nodiscard]] const JsonObject* as_object() const noexcept { return std::get_if<JsonObject>(&value); }
    [[nodiscard]] const JsonArray* as_array() const noexcept { return std::get_if<JsonArray>(&value); }
    [[nodiscard]] const std::string* as_string() const noexcept { return std::get_if<std::string>(&value); }
    [[nodiscard]] std::optional<bool> as_bool() const noexcept {
        if (const auto* b = std::get_if<bool>(&value)) return *b;
        return std::nullopt;
    }
    [[nodiscard]] std::optional<std::int64_t> as_int() const noexcept {
        if (const auto* i = std::get_if<std::int64_t>(&value)) return *i;
        return std::nullopt;
    }
    [[nodiscard]] std::optional<double> as_double() const noexcept {
        if (const auto* d = std::get_if<double>(&value)) return *d;
        if (const auto* i = std::get_if<std::int64_t>(&value)) return static_cast<double>(*i);
        return std::nullopt;
    }

    [[nodiscard]] const JsonValue* get(std::string_view key) const noexcept;
    [[nodiscard]] std::string get_string(std::string_view key, std::string_view fallback = "") const;
    [[nodiscard]] bool get_bool(std::string_view key, bool fallback = false) const noexcept;
    [[nodiscard]] std::int64_t get_int(std::string_view key, std::int64_t fallback = 0) const noexcept;
    [[nodiscard]] double get_double(std::string_view key, double fallback = 0.0) const noexcept;

    [[nodiscard]] std::string dump(bool pretty = false, int indent = 0) const;

    static std::optional<JsonValue> parse(std::string_view input, std::string* error_out = nullptr);

    bool operator==(const JsonValue&) const = default;
};

}  // namespace adi
