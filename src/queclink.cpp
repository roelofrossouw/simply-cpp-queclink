#include "sc/queclink/queclink.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace sc::queclink {
    namespace {
        bool all_digits(const std::string_view text) {
            return !text.empty() && std::ranges::all_of(text, [](const unsigned char c) { return std::isdigit(c) != 0; });
        }

        std::optional<double> number(const std::string_view text) {
            if (text.empty()) return std::nullopt;
            const auto begin = text.data() + (text.front() == '+' ? 1 : 0);
            double value = 0;
            const auto [end, error] = std::from_chars(begin, text.data() + text.size(), value);
            if (error != std::errc{} || end != text.data() + text.size() || !std::isfinite(value)) return std::nullopt;
            return value;
        }

        // A field that may be empty, or must be a number: false for anything else.
        bool empty_or_number(const std::string_view text) { return text.empty() || number(text).has_value(); }

        std::vector<std::string> split(const std::string_view text) {
            std::vector<std::string> out;
            std::size_t at = 0;
            while (true) {
                const auto comma = text.find(',', at);
                out.emplace_back(text.substr(at, comma == std::string_view::npos ? std::string_view::npos : comma - at));
                if (comma == std::string_view::npos) break;
                at = comma + 1;
            }
            return out;
        }

        // The position block starting at fields[i], when its shape is one: 11 fields, the 7th a
        // 14-digit time, the coordinates numbers in range (or empty), the rest numbers or empty.
        std::optional<position> block_at(const std::vector<std::string> &fields, const std::size_t i, const std::size_t end) {
            if (i + 10 >= end) return std::nullopt;
            const auto &time = fields[i + 6];
            if (time.size() != 14 || !all_digits(time)) return std::nullopt;
            for (std::size_t k = 0; k < 6; ++k)
                if (!empty_or_number(fields[i + k])) return std::nullopt;
            const auto longitude = number(fields[i + 4]), latitude = number(fields[i + 5]);
            if (longitude.has_value() != latitude.has_value()) return std::nullopt;
            if (longitude && (std::abs(*longitude) > 180 || std::abs(*latitude) > 90)) return std::nullopt;
            position p;
            if (const auto accuracy = number(fields[i])) p.accuracy = static_cast<int>(*accuracy);
            p.speed_kmh = number(fields[i + 1]);
            p.azimuth = number(fields[i + 2]);
            p.altitude_m = number(fields[i + 3]);
            p.longitude = longitude;
            p.latitude = latitude;
            p.gps_time_ms = parse_time(time);
            if (!p.gps_time_ms) return std::nullopt;
            p.mcc = fields[i + 7];
            p.mnc = fields[i + 8];
            p.lac = fields[i + 9];
            p.cell = fields[i + 10];
            return p;
        }

        std::string iso(const std::int64_t ms) {
            const std::chrono::sys_time<std::chrono::milliseconds> at{std::chrono::milliseconds{ms}};
            const auto day = std::chrono::floor<std::chrono::days>(at);
            const std::chrono::year_month_day date{day};
            const std::chrono::hh_mm_ss time{at - day};
            char out[32];
            std::snprintf(out, sizeof out, "%04d-%02u-%02uT%02d:%02d:%02dZ", static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                          static_cast<unsigned>(date.day()), static_cast<int>(time.hours().count()), static_cast<int>(time.minutes().count()),
                          static_cast<int>(time.seconds().count()));
            return out;
        }
    }

    const char *kind_name(const kind k) {
        switch (k) {
            case kind::report: return "report";
            case kind::buffered: return "buffered";
            case kind::ack: return "ack";
        }
        return "report";
    }

    bool position::usable() const {
        return latitude && longitude && !(*latitude == 0 && *longitude == 0) && gps_time_ms;
    }

    json position::to_json() const {
        const auto value = [](const auto &optional) { return optional ? json(*optional) : json(nullptr); };
        const auto text = [](const std::string &s) { return s.empty() ? json(nullptr) : json(s); };
        return {{"gpstime", gps_time_ms ? json(iso(*gps_time_ms)) : json(nullptr)},
                {"lat", value(latitude)}, {"lng", value(longitude)},
                {"speed", value(speed_kmh)}, {"ang", value(azimuth)}, {"alt", value(altitude_m)},
                {"accuracy", value(accuracy)},
                {"mcc", text(mcc)}, {"mnc", text(mnc)}, {"lac", text(lac)}, {"cell", text(cell)}};
    }

    const position *message::latest() const {
        const position *best = nullptr;
        for (const auto &p: positions)
            if (p.usable() && (!best || *p.gps_time_ms >= *best->gps_time_ms)) best = &p;
        if (best) return best;
        return positions.empty() ? nullptr : &positions.back();
    }

    std::optional<std::int64_t> parse_time(const std::string_view text) {
        if (text.size() != 14 || !all_digits(text)) return std::nullopt;
        const auto part = [&](const std::size_t at, const std::size_t n) {
            int value = 0;
            std::from_chars(text.data() + at, text.data() + at + n, value);
            return value;
        };
        const std::chrono::year_month_day date{std::chrono::year{part(0, 4)}, std::chrono::month{static_cast<unsigned>(part(4, 2))},
                                               std::chrono::day{static_cast<unsigned>(part(6, 2))}};
        const int hour = part(8, 2), minute = part(10, 2), second = part(12, 2);
        if (!date.ok() || hour > 23 || minute > 59 || second > 60) return std::nullopt;
        const auto at = std::chrono::sys_days{date} + std::chrono::hours{hour} + std::chrono::minutes{minute} + std::chrono::seconds{second};
        return std::chrono::duration_cast<std::chrono::milliseconds>(at.time_since_epoch()).count();
    }

    std::optional<message> parse(std::string_view text) {
        while (!text.empty() && (text.front() == '\r' || text.front() == '\n' || text.front() == ' ')) text.remove_prefix(1);
        while (!text.empty() && (text.back() == '\r' || text.back() == '\n' || text.back() == ' ')) text.remove_suffix(1);
        message m;
        m.text = std::string{text};
        if (!text.empty() && text.back() == '$') text.remove_suffix(1);
        else m.text += '$';

        struct prefix {
            std::string_view text;
            kind k;
        };
        static constexpr prefix prefixes[]{{"+RESP:", kind::report}, {"+BUFF:", kind::buffered}, {"+ACK:", kind::ack}};
        const auto found = std::ranges::find_if(prefixes, [&](const prefix &p) { return text.starts_with(p.text); });
        if (found == std::end(prefixes)) return std::nullopt;
        m.kind = found->k;
        text.remove_prefix(found->text.size());

        const auto comma = text.find(',');
        if (comma == std::string_view::npos || comma == 0) return std::nullopt;
        m.type = std::string{text.substr(0, comma)};
        if (!std::ranges::all_of(m.type, [](const unsigned char c) { return std::isalnum(c) != 0; })) return std::nullopt;
        m.fields = split(text.substr(comma + 1));
        if (m.fields.size() < 3) return std::nullopt;
        m.protocol_version = m.fields[0];
        m.imei = m.fields[1];
        m.device_name = m.fields[2];
        if (m.imei.size() < 10 || m.imei.size() > 17 || !all_digits(m.imei)) return std::nullopt;

        // The last fields: the send time and the count (4 hex digits), when they're there.
        auto end = m.fields.size();
        if (end >= 5) {
            const auto &count = m.fields[end - 1];
            if (count.size() == 4 && std::ranges::all_of(count, [](const unsigned char c) { return std::isxdigit(c) != 0; })) {
                m.count = count;
                --end;
                if (const auto sent = parse_time(m.fields[end - 1])) {
                    m.send_time_ms = sent;
                    --end;
                }
            }
        }
        for (std::size_t i = 3; i < end;) {
            if (auto p = block_at(m.fields, i, end)) {
                m.positions.push_back(std::move(*p));
                i += 11;
            } else {
                ++i;
            }
        }
        return m;
    }

    std::string acknowledgement(const message &m) {
        if (m.heartbeat()) return "+SACK:GTHBD," + m.protocol_version + "," + m.count + "$";
        return "+SACK:" + m.count + "$";
    }

    std::size_t message_end(const std::string_view input) {
        const auto dollar = input.find('$');
        return dollar == std::string_view::npos ? 0 : dollar + 1;
    }

    bool is_binary(const std::string_view input) {
        const auto limit = std::min(input.size(), input.find('$') == std::string_view::npos ? input.size() : input.find('$'));
        for (std::size_t i = 0; i < limit; ++i) {
            const auto c = static_cast<unsigned char>(input[i]);
            if ((c < 0x20 && c != '\r' && c != '\n') || c >= 0x7f) return true;
        }
        return false;
    }
}
