#pragma once
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

namespace ubisum {

// One journal shared by all fakes, in the order of the calls. Tests compare
// sequences of calls, not separate flags; otherwise an error of order
// (spec 5.2, section 9.4) slips through. Heap containers are fine here:
// fakes exist only in host tests.
class CallJournal {
public:
    void add(const char* fmt, ...) {
        char buf[256];
        va_list a;
        va_start(a, fmt);
        std::vsnprintf(buf, sizeof buf, fmt, a);
        va_end(a);
        calls.emplace_back(buf);
    }

    void clear() { calls.clear(); }

    // Index of the first call that starts with prefix, at or after from; -1 if none.
    int find(const std::string& prefix, int from = 0) const {
        for (int i = from; i < static_cast<int>(calls.size()); ++i)
            if (calls[i].rfind(prefix, 0) == 0) return i;
        return -1;
    }

    bool has(const std::string& prefix) const { return find(prefix) >= 0; }

    int countOf(const std::string& prefix) const {
        int n = 0;
        for (const auto& c : calls)
            if (c.rfind(prefix, 0) == 0) ++n;
        return n;
    }

    // The prefixes occur in this order (other calls may be in between).
    bool inOrder(const std::vector<std::string>& prefixes) const {
        int at = 0;
        for (const auto& p : prefixes) {
            const int i = find(p, at);
            if (i < 0) return false;
            at = i + 1;
        }
        return true;
    }

    std::string dump() const {
        std::string s;
        for (const auto& c : calls) s += "  " + c + "\n";
        return s;
    }

    std::vector<std::string> calls;
};

// "30s" for whole seconds, "1500us" otherwise.
inline std::string formatUs(unsigned long long us) {
    char buf[32];
    if (us % 1'000'000ULL == 0)
        std::snprintf(buf, sizeof buf, "%llus", us / 1'000'000ULL);
    else
        std::snprintf(buf, sizeof buf, "%lluus", us);
    return buf;
}

} // namespace ubisum
