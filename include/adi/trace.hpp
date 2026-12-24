#pragma once
#include "adi/ptah.hpp"
#include <string_view>

namespace adi::ptah {
struct Document {
    std::string bytes;
    std::string mode{"100644"};
    bool operator==(const Document&) const = default;
};
using Documents = std::map<std::string,Document>;

struct Match {
    std::string path;
    std::size_t line;
    std::size_t column; // 1-based byte offset of first match
    std::string text;
};

// Immutable, in-memory line index. Hash collisions only add candidates.
class LiteralIndex {
public:
    explicit LiteralIndex(Documents documents);
    [[nodiscard]] std::vector<Match> find(std::string_view literal) const;
private:
    struct Line { std::size_t file, row, start, length; };
    std::vector<std::pair<std::string,Document>> files_;
    std::vector<Line> lines_;
    std::vector<std::vector<std::uint32_t>> postings_;
};

struct Fact {
    std::string id;
    std::string path; // empty for a derived fact
    std::vector<std::string> dependencies;
    std::set<std::pair<std::string,std::string>> uses; // consumer, run ID
    std::set<std::string> tests;
};
struct Impact {
    Report before, after;
    std::set<std::string> invalidated, evaluated, rerun, uncovered, unmapped;
    std::map<std::string,std::set<std::string>> causes;
    std::set<std::pair<std::string,std::string>> uses;
};

// The host supplies complete path inventories and an independently pinned,
// topologically ordered fact ledger. Changed evidence retires a prior receipt.
[[nodiscard]] Impact trace_changes(const Documents& base, const Documents& next,
                                   const std::vector<Fact>& facts);
} // namespace adi::ptah
