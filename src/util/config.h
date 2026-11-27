// Tiny reader for config/cane.toml: flat `key = value` lines, `[section]` headers, `#` comments, and
// "quoted" strings. Keys become "section.key". Enough for our tunables; not a full TOML parser.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

class Config {
public:
    bool load(const std::string& path);  // false if the file can't be read (defaults are used)
    void parse(const std::string& text);

    double num(const std::string& key, double def) const;
    int integer(const std::string& key, int def) const { return static_cast<int>(num(key, def)); }
    std::string str(const std::string& key, const std::string& def = "") const;
    bool flag(const std::string& key, bool def) const;

    // Keys in the file that nothing asked for: almost always a typo, which would silently keep the default.
    std::vector<std::string> unused_keys() const;
    std::vector<std::string> errors;  // lines that didn't parse

private:
    const std::string* find(const std::string& key) const;
    std::map<std::string, std::string> kv_;
    mutable std::set<std::string> used_;
};
