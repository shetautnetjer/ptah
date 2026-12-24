#pragma once
#include "adi/trace.hpp"
#include <chrono>
#include <compare>
#include <memory>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include <mutex>
#include <stdexcept>

namespace adi::ptah {

// Canonical IDs come from a trusted host. This table has no filesystem authority.
struct WorkspaceKey {
    std::string repository;
    std::string worktree;
    auto operator<=>(const WorkspaceKey&) const = default;
};

struct SearchSample {
    std::vector<Match> matches;
    std::chrono::nanoseconds lookup_time;
};

class WorkspaceIndex {
    using Index = std::shared_ptr<const LiteralIndex>;
public:
    class Snapshot {
        friend class WorkspaceIndex;
        std::string revision_;
        Index index_;
        Snapshot(std::string revision, Index index)
            : revision_(std::move(revision)), index_(std::move(index)) {}
    public:
        [[nodiscard]] const std::string& revision() const noexcept { return revision_; }
        [[nodiscard]] bool shares_index(const Snapshot& other) const noexcept {
            return index_ == other.index_;
        }
        [[nodiscard]] SearchSample find(std::string_view q) const {
            using Clock = std::chrono::steady_clock;
            auto begin = Clock::now();
            auto matches = index_->find(q);
            return {std::move(matches),
                std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-begin)};
        }
    };
    using View = std::shared_ptr<const Snapshot>;

    [[nodiscard]] View pin(const WorkspaceKey& key) const {
        std::lock_guard lock(mu_);
        auto it = views_.find(key);
        return it == views_.end() ? View{} : it->second;
    }

    // An empty expected view means insert if absent. Build outside the registry lock.
    [[nodiscard]] View publish(const WorkspaceKey& key, View expected,
                               std::string revision, Documents documents) {
        if (key.repository.empty() || key.worktree.empty() || revision.empty())
            throw std::invalid_argument("empty workspace identity");
        if (pin(key) != expected) return {};
        View next(new Snapshot(std::move(revision),
                               std::make_shared<const LiteralIndex>(std::move(documents))));
        std::lock_guard lock(mu_);
        auto it = views_.find(key);
        if (it == views_.end()) {
            if (expected) return {};
            views_.emplace(key,next);
        } else {
            if (it->second != expected) return {};
            it->second=next;
        }
        return next;
    }

    // Issue a fresh token even when two worktrees share identical content.
    [[nodiscard]] bool fork_view(const WorkspaceKey& target, const WorkspaceKey& source,
                                 View expected) {
        if (!expected || target.worktree.empty() || target.repository != source.repository)
            return false;
        std::lock_guard lock(mu_);
        auto it = views_.find(source);
        if (it == views_.end() || it->second != expected || views_.contains(target))
            return false;
        views_.emplace(target,View(new Snapshot(expected->revision_,expected->index_)));
        return true;
    }

    [[nodiscard]] bool erase(const WorkspaceKey& key, View expected) {
        std::lock_guard lock(mu_);
        auto it=views_.find(key);
        if (it == views_.end() || it->second != expected) return false;
        views_.erase(it);
        return true;
    }
private:
    mutable std::mutex mu_;
    std::map<WorkspaceKey,View> views_;
};
} // namespace adi::ptah
