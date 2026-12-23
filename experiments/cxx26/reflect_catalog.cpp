#include <meta>
#include <array>
#include <string_view>
#include <type_traits>
#include <iostream>
#include <cstdint>

struct MemoryRecord { std::int64_t count; bool consent; };
consteval auto fields(){
    auto members = std::meta::nonstatic_data_members_of(^^MemoryRecord, std::meta::access_context::current());
    if (members.size()!=2) throw "unexpected field count";
    return std::array<std::meta::info,2>{members[0],members[1]};
}
int main(){
    static constexpr auto members=fields();
    // Compiler-generated field names, not a proof of origin or runtime values.
    template for (constexpr auto field : members) {
        // Stable operation-schema tag, not the compiler's implementation-specific type spelling.
        constexpr auto t = std::meta::type_of(field);
        using field_type = [:t:];
        constexpr std::string_view tag = std::is_same_v<field_type, std::int64_t> ? "i64" :
                                         std::is_same_v<field_type, bool> ? "bool" : "unsupported";
        std::cout << std::meta::identifier_of(field) << ":" << tag << "\n";
    }
}
