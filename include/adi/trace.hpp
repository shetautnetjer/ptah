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

// One trusted host, one immutable baseline, sequential invocations.
// A run describes a single computation. Its output depends on every read.
class FactJournal {
public:
    explicit FactJournal(Documents baseline);
    void begin(std::string consumer, std::string run, std::string test = {});
    [[nodiscard]] std::string read(const std::string& id);
    void derive(const std::string& name, std::string value);
    [[nodiscard]] const std::vector<Fact>& facts() const { return facts_; }
    [[nodiscard]] Impact impact(const Documents& candidate) const;
private:
    Documents baseline_;
    std::vector<Fact> facts_;
    std::map<std::string,std::size_t> positions_;
    std::map<std::string,std::string> outputs_;
    std::set<std::pair<std::string,std::string>> seen_;
    std::pair<std::string,std::string> current_;
    std::set<std::string> reads_;
    std::string test_;
    bool active_{};
};
} // namespace adi::ptah
