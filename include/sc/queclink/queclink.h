#pragma once

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Queclink's @Track protocol, text (ASCII) form: the messages GV300-family trackers (GV300, GV300W,
// GV320, GV350, GV355 ...) send to their server over TCP or UDP, parsed, and the server's answers.
//
// A message is comma-separated text ending in '$':
//   +RESP:GTFRI,<protocol version>,<IMEI>,<device name>,...,<send time>,<count>$
// "+RESP:" a report as it happens, "+BUFF:" one the device kept while it had no connection and
// sends late, "+ACK:" a device's answer to a command (and its heartbeat, +ACK:GTHBD). The fields
// between the device name and the send time depend on the report, the device and the protocol
// version, so the parser keeps them all and finds the position blocks in them by their shape:
//   <GPS accuracy>,<speed km/h>,<azimuth>,<altitude m>,<longitude>,<latitude>,<GPS UTC time
//   YYYYMMDDHHMMSS>,<MCC>,<MNC>,<LAC hex>,<cell id hex>
// (longitude first). Times are UTC.
//
// The protocol's binary (HEX) form isn't parsed; is_binary() tells it apart, so a server can count
// and refuse it.
namespace sc::queclink {
    using json = nlohmann::ordered_json;

    enum class kind {
        report,   // +RESP:
        buffered, // +BUFF:
        ack,      // +ACK:
    };
    const char *kind_name(kind k); // "report", "buffered", "ack"

    struct position {
        std::optional<int> accuracy;        // 0: no fix; 1 to 50 the fix's HDOP-like quality
        std::optional<double> speed_kmh;
        std::optional<double> azimuth;      // degrees, 0 north
        std::optional<double> altitude_m;
        std::optional<double> longitude;
        std::optional<double> latitude;
        std::optional<std::int64_t> gps_time_ms; // UTC, milliseconds since the epoch
        std::string mcc, mnc, lac, cell;    // the serving cell, as sent (LAC and cell id hex)

        // Coordinates that aren't 0,0 and a time: a position worth showing. A fix with accuracy 0
        // is the last known one, still reported.
        [[nodiscard]] bool usable() const;
        [[nodiscard]] json to_json() const;
    };

    struct message {
        enum kind kind = kind::report;
        std::string type;             // "GTFRI", "GTIGN", "GTHBD" ...
        std::string protocol_version; // 6 hex digits: device type (2) and version (4)
        std::string imei;
        std::string device_name;
        std::vector<std::string> fields; // every field after the type, in order (the count last)
        std::vector<position> positions; // the position blocks found, in the order sent
        std::optional<std::int64_t> send_time_ms; // UTC, when the device sent it
        std::string count;            // the message's number, 4 hex digits, for the answer
        std::string text;             // the message as received, its '$' included

        // The newest usable position, else the last one; nullptr when there's none.
        [[nodiscard]] const position *latest() const;
        // A heartbeat (+ACK:GTHBD), which wants +SACK:GTHBD back.
        [[nodiscard]] bool heartbeat() const { return kind == kind::ack && type == "GTHBD"; }
    };

    // One message's text (the trailing '$' and line ends optional); nullopt when it isn't an
    // @Track text message: no known prefix, no type, fewer than 3 fields, or an IMEI that isn't
    // 10 to 17 digits.
    std::optional<message> parse(std::string_view text);

    // The server's answer: +SACK:GTHBD,<protocol version>,<count>$ for a heartbeat, else
    // +SACK:<count>$ (what a device set to want acknowledgements waits for, sending again without).
    std::string acknowledgement(const message &m);

    // Where the next message ends in a stream: the index just past its '$', or 0 when there's no
    // '$' yet.
    std::size_t message_end(std::string_view input);

    // A binary (HEX mode) message: one starting "+RSP", "+BSP", "+EVT", "+BVT", "+INF", "+ACK" ...
    // followed by bytes that aren't text, or any control byte before the first '$'.
    bool is_binary(std::string_view input);

    // "YYYYMMDDHHMMSS" as UTC milliseconds since the epoch; nullopt when it isn't a valid time.
    std::optional<std::int64_t> parse_time(std::string_view text);
}
