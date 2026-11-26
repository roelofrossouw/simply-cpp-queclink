# simply-cpp-queclink

C++20 parser for Queclink's @Track text protocol (GV300, GV320 and the rest of the family):
`+RESP:`, `+BUFF:` and `+ACK:` messages, their position blocks, and the server's `+SACK`
acknowledgements.

## Usage

```cmake
find_package(sc-queclink 1.0.0 REQUIRED CONFIG)
target_link_libraries(app PRIVATE sc::sc-queclink-shared)
```

```cpp
#include <sc/queclink/queclink.h>

std::string buffer = /* bytes from the device */;
while (const auto end = sc::queclink::message_end(buffer)) {
    if (const auto m = sc::queclink::parse(std::string_view{buffer}.substr(0, end))) {
        // m->kind (report, buffered, ack), m->type ("GTFRI"), m->imei, m->protocol_version,
        // m->fields (every field after the type), m->positions, m->send_time_ms, m->count
        if (const auto *at = m->latest()) std::cout << at->to_json().dump() << '\n';
        if (m->heartbeat()) send(sc::queclink::acknowledgement(*m)); // +SACK:GTHBD,<version>,<count>$
    }
    buffer.erase(0, end);
}
```

Position blocks are found by their shape (accuracy, speed, azimuth, altitude, longitude, latitude,
a 14-digit GPS time, MCC, MNC, LAC, cell), so every report type with positions is read without a
table per type. `is_binary()` tells HEX-mode input apart; it isn't parsed.

## Build and test

`scripts/install.sh` builds, tests and installs; `scripts/deploy.sh <server>` builds the packages
on a build server. Licence: Apache 2.0.
