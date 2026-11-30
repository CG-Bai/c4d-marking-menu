#ifndef MARKING_SEARCH_RANKING_H
#define MARKING_SEARCH_RANKING_H
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace marking
{
inline std::vector<std::string> SplitSearchTokens(std::string_view query)
{
    std::vector<std::string> tokens;
    std::string current;
    for (char ch : query)
    {
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')
        {
            if (!current.empty()) { tokens.push_back(std::move(current)); current.clear(); }
        }
        else
        {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
            current.push_back(ch);
        }
    }
    if (!current.empty()) tokens.push_back(std::move(current));
    return tokens;
}

inline bool IsWordBoundaryAt(std::string_view haystack, size_t pos)
{
    if (pos == 0) return true;
    const char prev = haystack[pos - 1];
    return prev == ' ' || prev == '\t' || prev == '/' || prev == '-' || prev == '_' || prev == '(' || prev == '[' || prev == ':';
}

inline int ScoreNameToken(std::string_view name, std::string_view token, int exactBase, int prefixBase, int boundaryBase, int substringBase)
{
    if (name.empty() || token.empty()) return 0;
    if (name == token) return exactBase;
    const size_t pos = name.find(token);
    if (pos == std::string_view::npos) return 0;
    const int lengthPenalty = static_cast<int>(std::min<size_t>(120, name.size()));
    if (pos == 0) return prefixBase - lengthPenalty;
    if (IsWordBoundaryAt(name, pos)) return boundaryBase - lengthPenalty;
    return substringBase - lengthPenalty;
}

// Scores a command against pre-lowercased fields. Returns 0 when any token fails to match,
// or a positive relevance score prioritizing ID > exact title > prefix > boundary > substring > metadata > help.
inline int ScoreSearchFields(const std::vector<std::string>& tokens,
    std::string_view idStr,
    std::string_view primaryName,
    std::string_view secondaryName,
    std::string_view hostName,
    std::string_view metadata,
    std::string_view helpText)
{
    if (tokens.empty()) return 1;
    int total = 0;
    for (const std::string& token : tokens)
    {
        int best = 0;
        if (idStr == token) best = 10000;
        best = std::max(best, ScoreNameToken(primaryName, token, 5000, 2600, 1400, 900));
        best = std::max(best, ScoreNameToken(secondaryName, token, 4600, 2300, 1250, 800));
        best = std::max(best, ScoreNameToken(hostName, token, 4600, 2300, 1250, 800));
        if (best == 0 && idStr.find(token) != std::string_view::npos) best = 450;
        if (best == 0 && metadata.find(token) != std::string_view::npos) best = 300;
        if (best == 0 && helpText.find(token) != std::string_view::npos) best = 50;
        if (best == 0) return 0;
        total += best;
    }
    return total;
}
}
#endif
