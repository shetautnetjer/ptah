#include "adi/ptah.hpp"

#include <charconv>
#include <iostream>
#include <string_view>

namespace {

std::vector<std::string> split(std::string_view s, char delimiter) {
    std::vector<std::string> out;
    for (;;) {
        auto cut = s.find(delimiter);
        out.emplace_back(s.substr(0, cut));
        if (cut == s.npos) return out;
        s.remove_prefix(cut + 1);
    }
}

bool token(const std::string& s) {
    return !s.empty() && s.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-") == s.npos;
}

std::string decide(const std::string& line, bool text_mode, bool corroborate) {
    using namespace adi;
    using namespace adi::ptah;
    auto row = split(line, '\t');
    if (row.size() != (text_mode ? 6u : 5u) || !token(row[0]) || !token(row[1]) ||
        !token(row[2]) || row[3].empty() || row[3].front() == '0') return "defer";
    Head h;
    auto first = row[3].data();
    auto last = first + row[3].size();
    auto [p, ec] = std::from_chars(first, last, h.revision);
    if (ec != std::errc{} || p != last) return "defer";
    Claim c{"claim", {row[0], row[1], row[2]}, "value", TypedValue{true}, {}};
    if (text_mode) {
        if (!token(row[5])) return "defer";
        c.expected.data = row[5];
    }

    std::vector<Observation> observations;
    for (const auto& record : split(row[4], ';')) {
        auto parts = split(record, ',');
        if (parts.size() != 6) return "defer";
        auto& o = observations.emplace_back();
        o.subject_id = parts[0];
        o.permission_scope = parts[1];
        o.provenance.source = parts[2];
        o.provenance.revision = parts[3];
        o.settlement_state = parts[4];
        o.uncertainty.abstained = false;
        if (text_mode && token(parts[5])) o.fields["value"].data = parts[5];
        else if (!text_mode && (parts[5] == "allow" || parts[5] == "deny"))
            o.fields["value"].data = (parts[5] == "allow");
    }
    std::vector<Claim> claims{c};
    Heads heads{{c.key, h}};
    if (corroborate) {
        if (c.key.source == "witness") return "defer";
        Claim witness = c;
        witness.id = "witness";
        witness.key.source = "witness";
        claims.push_back(witness);
        heads[witness.key] = h;
    }
    auto report = verify(claims, heads, observations);
    if (corroborate && report.at("witness").verdict != report.at(c.id).verdict)
        return "defer";
    switch (report.at(c.id).verdict) {
        case Verdict::verified: return text_mode ? "verified" : "allow";
        case Verdict::refuted: return text_mode ? "refuted" : "deny";
        case Verdict::deferred: return "defer";
    }
    return "defer";
}

}  // namespace

int main(int argc, char** argv) {
    const std::string_view mode = argc >= 2 ? argv[1] : "";
    if (argc > 2 || (argc == 2 && mode != "--text" && mode != "--corroborate")) {
        std::cerr << "usage: ptah-verify [--text | --corroborate] < records.tsv\n";
        return 2;
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.ends_with('\r')) line.pop_back();
        std::cout << decide(line, mode == "--text", mode == "--corroborate") << '\n';
    }
    return std::cin.bad() || !std::cout ? 1 : 0;
}
