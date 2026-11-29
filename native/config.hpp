#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace soraxhook {
inline constexpr char kConfigPath[] = "/sdcard/Documents/MinamotoDev/SoraXHook/config.yaml";
inline constexpr size_t kMaxConfigBytes = 4096;
struct Config {
    std::string network_country = "us";
    std::string sim_country;
    bool spoof_carrier = true;
    std::string carrier_mcc;
    std::string carrier_mnc;
    std::string carrier_name;
    bool valid = true;
};
inline Config DefaultConfig() {
    Config config;
    config.sim_country = config.network_country;
    return config;
}
inline Config InvalidConfig() {
    Config config = DefaultConfig();
    config.valid = false;
    return config;
}
inline std::string_view Trim(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == s.npos) return {};
    return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}
// Deliberately supports only this module's flat YAML schema, not general YAML.
// Reject unsupported syntax instead of silently accepting a partial document.
inline bool ParseScalar(std::string_view raw, std::string& out) {
    raw = Trim(raw);
    if (raw.empty() || raw.front() == '#') return false;
    if (raw.front() == '\'' || raw.front() == '"') {
        const char quote = raw.front();
        const auto close = raw.find(quote, 1);
        if (close == raw.npos) return false;
        const auto tail = Trim(raw.substr(close + 1));
        if (!tail.empty() && !tail.starts_with('#')) return false;
        out.assign(raw.substr(1, close - 1));
        return true;
    }
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '#' && i && (raw[i - 1] == ' ' || raw[i - 1] == '\t')) {
            raw = Trim(raw.substr(0, i));
            break;
        }
    }
    out.assign(raw);
    return !out.empty();
}
inline bool ParseCountry(std::string_view value, std::string& out) {
    if (value.size() != 2) return false;
    out.clear();
    for (char c : value) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        if (c < 'a' || c > 'z') return false;
        out += c;
    }
    return true;
}
inline bool ParseBool(std::string_view value, bool& out) {
    if (value == "true") { out = true; return true; }
    if (value == "false") { out = false; return true; }
    return false;
}
inline bool ParseDigits(std::string_view value, size_t minimum, size_t maximum, std::string& out) {
    if (value.size() < minimum || value.size() > maximum) return false;
    for (char c : value) {
        if (c < '0' || c > '9') return false;
    }
    out.assign(value);
    return true;
}
inline bool ParseName(std::string_view value, std::string& out) {
    if (value.empty() || value.size() > 64) return false;
    for (unsigned char c : value) {
        if (c < 0x20 || c > 0x7e) return false;
    }
    out.assign(value);
    return true;
}
inline Config ParseConfig(std::string_view input) {
    if (input.size() > kMaxConfigBytes || input.find('\0') != input.npos) return InvalidConfig();
    if (input.starts_with("\xef\xbb\xbf")) input.remove_prefix(3);
    Config result;
    bool seen_any = false;
    bool seen_network = false;
    bool seen_sim = false;
    bool seen_spoof = false;
    bool seen_mcc = false;
    bool seen_mnc = false;
    bool seen_name = false;
    while (!input.empty()) {
        const auto end = input.find('\n');
        auto line = Trim(input.substr(0, end));
        input = end == input.npos ? std::string_view{} : input.substr(end + 1);
        if (line.empty() || line.starts_with('#')) continue;
        if (line == "---" && !seen_any) continue;
        const auto colon = line.find(':');
        if (colon == line.npos) return InvalidConfig();
        const auto key = Trim(line.substr(0, colon));
        std::string value;
        if (!ParseScalar(line.substr(colon + 1), value)) return InvalidConfig();
        if (key == "network_country_iso") {
            if (seen_network || !ParseCountry(value, result.network_country)) return InvalidConfig();
            seen_network = true;
        } else if (key == "sim_country_iso") {
            if (seen_sim || !ParseCountry(value, result.sim_country)) return InvalidConfig();
            seen_sim = true;
        } else if (key == "spoof_carrier") {
            if (seen_spoof || !ParseBool(value, result.spoof_carrier)) return InvalidConfig();
            seen_spoof = true;
        } else if (key == "carrier_mcc") {
            if (seen_mcc || !ParseDigits(value, 3, 3, result.carrier_mcc)) return InvalidConfig();
            seen_mcc = true;
        } else if (key == "carrier_mnc") {
            if (seen_mnc || !ParseDigits(value, 2, 3, result.carrier_mnc)) return InvalidConfig();
            seen_mnc = true;
        } else if (key == "carrier_name") {
            if (seen_name || !ParseName(value, result.carrier_name)) return InvalidConfig();
            seen_name = true;
        } else {
            return InvalidConfig();
        }
        seen_any = true;
    }
    if (result.carrier_mcc.empty() != result.carrier_mnc.empty()) return InvalidConfig();
    if (!result.carrier_name.empty() && result.carrier_mcc.empty()) return InvalidConfig();
    if (result.sim_country.empty()) result.sim_country = result.network_country;
    return result;
}
inline bool IsTarget(std::string_view process, std::string_view data_dir) {
    constexpr std::string_view package = "com.twitter.android";
    const bool name = process == package || process.starts_with("com.twitter.android:");
    return name && data_dir.ends_with("/com.twitter.android");
}
}
