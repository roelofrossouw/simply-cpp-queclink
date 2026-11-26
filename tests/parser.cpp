// The @Track text parser on messages in the GV300 family's layouts (made-up IMEIs and places):
// reports with one and two positions, a buffered one, ignition, a heartbeat and its answer, no fix,
// and what isn't a message.
#include <sc/queclink/queclink.h>
#include <sc_test.h>

#include <string>

using namespace sc::queclink;

int main() {
    SECTION("A fixed report (GTFRI) with one position");
    {
        const auto m = parse("+RESP:GTFRI,270C03,135790246811220,GV300,12450,10,1,1,4.3,92,70.0,28.047305,-26.204103,"
                             "20261126081254,0655,0001,18d8,6141,00,2000.0,00012:34:56,,,80,210100,,,,20261126081256,11F0$");
        CHECK(m.has_value());
        if (m) {
            CHECK(m->kind == kind::report);
            CHECK_EQ(m->type, std::string{"GTFRI"});
            CHECK_EQ(m->protocol_version, std::string{"270C03"});
            CHECK_EQ(m->imei, std::string{"135790246811220"});
            CHECK_EQ(m->device_name, std::string{"GV300"});
            CHECK_EQ(m->count, std::string{"11F0"});
            CHECK(m->send_time_ms == parse_time("20261126081256"));
            CHECK_EQ(m->positions.size(), std::size_t{1});
            const auto *p = m->latest();
            CHECK(p != nullptr);
            if (p) {
                CHECK(p->usable());
                CHECK(p->accuracy == 1);
                CHECK(p->speed_kmh == 4.3);
                CHECK(p->azimuth == 92.0);
                CHECK(p->altitude_m == 70.0);
                CHECK(p->longitude == 28.047305);
                CHECK(p->latitude == -26.204103);
                CHECK(p->gps_time_ms == parse_time("20261126081254"));
                CHECK_EQ(p->mcc, std::string{"0655"});
                CHECK_EQ(p->lac, std::string{"18d8"});
                CHECK_EQ(p->cell, std::string{"6141"});
                const auto j = p->to_json();
                CHECK_EQ(j["gpstime"], json("2026-11-26T08:12:54Z"));
                CHECK_EQ(j["lat"], json(-26.204103));
                CHECK_EQ(j["lng"], json(28.047305));
                CHECK_EQ(j["ang"], json(92.0));
            }
            CHECK_EQ(m->text.back(), '$');
            CHECK_EQ(acknowledgement(*m), std::string{"+SACK:11F0$"});
        }
    }

    SECTION("Two positions: latest() is the newest usable one");
    {
        const auto m = parse("+RESP:GTFRI,270C03,135790246811220,,12450,10,2,"
                             "1,50.0,180,1500.0,28.1,-26.1,20261126081300,0655,0001,18d8,6141,00,"
                             "1,60.0,181,1500.0,28.2,-26.2,20261126081330,0655,0001,18d8,6141,00,"
                             "2000.0,00012:34:56,,,80,210100,,,,20261126081331,11F1$");
        CHECK(m.has_value());
        if (m) {
            CHECK_EQ(m->positions.size(), std::size_t{2});
            CHECK(m->latest() == &m->positions[1]);
            CHECK(m->latest()->speed_kmh == 60.0);
        }
    }

    SECTION("Buffered, ignition on (GTIGN), its own layout");
    {
        const auto m = parse("+BUFF:GTIGN,270C03,135790246811220,,500,0,4.3,92,70.0,28.047305,-26.204103,20261126060000,"
                             "0655,0001,18d8,6141,00,2000.0,20261126080000,0A0B$");
        CHECK(m.has_value());
        if (m) {
            CHECK(m->kind == kind::buffered);
            CHECK_EQ(std::string{kind_name(m->kind)}, std::string{"buffered"});
            CHECK_EQ(m->type, std::string{"GTIGN"});
            CHECK_EQ(m->positions.size(), std::size_t{1});
            CHECK(m->positions[0].accuracy == 0); // the last known position
            CHECK(m->positions[0].usable());
            CHECK_EQ(m->count, std::string{"0A0B"});
        }
    }

    SECTION("No fix: empty coordinates, kept but not usable");
    {
        const auto m = parse("+RESP:GTFRI,270C03,135790246811220,,12450,10,1,0,,,,,,20261126081254,0655,0001,18d8,6141,00,,,,,80,210100,,,,20261126081256,11F2$");
        CHECK(m.has_value());
        if (m) {
            CHECK_EQ(m->positions.size(), std::size_t{1});
            CHECK(!m->positions[0].usable());
            CHECK(m->latest() == &m->positions[0]);
            CHECK(m->positions[0].to_json()["lat"].is_null());
        }
        const auto zero = parse("+RESP:GTFRI,270C03,135790246811220,,12450,10,1,0,0.0,0,0.0,0.000000,0.000000,20261126081254,,,,,00,,,,,80,210100,,,,20261126081256,11F3$");
        CHECK(zero && zero->positions.size() == 1 && !zero->positions[0].usable());
    }

    SECTION("The heartbeat and its answer");
    {
        const auto m = parse("+ACK:GTHBD,270C03,135790246811220,,20261126081256,11F4$\r\n");
        CHECK(m.has_value());
        if (m) {
            CHECK(m->kind == kind::ack);
            CHECK(m->heartbeat());
            CHECK(m->positions.empty());
            CHECK(m->latest() == nullptr);
            CHECK(m->send_time_ms == parse_time("20261126081256"));
            CHECK_EQ(acknowledgement(*m), std::string{"+SACK:GTHBD,270C03,11F4$"});
            CHECK_EQ(m->text, std::string{"+ACK:GTHBD,270C03,135790246811220,,20261126081256,11F4$"});
        }
        const auto answer = parse("+ACK:GTFRI,270C03,135790246811220,,0001,20261126081256,11F5$");
        CHECK(answer && !answer->heartbeat() && answer->count == "11F5");
    }

    SECTION("Without the '$'; few fields");
    {
        const auto m = parse("+RESP:GTPNA,270C03,135790246811220,,20261126081256,11F6");
        CHECK(m && m->text.back() == '$' && m->count == "11F6");
        const auto short_one = parse("+RESP:GTXYZ,270C03,135790246811220,"); // an empty device name
        CHECK(!parse("+RESP:GTXYZ,270C03,135790246811220").has_value()); // no device name field
        CHECK(short_one && short_one->count.empty() && short_one->positions.empty());
    }

    SECTION("Not messages");
    for (const char *bad: {"", "$", "hello$", "+RESP:$", "+RESP:,1,2,3$", "+RESP:GT FRI,270C03,135790246811220,,$",
                           "+RESP:GTFRI,270C03,12345,,20261126081256,11F0$", "+RESP:GTFRI,270C03,13579024681122X,,$",
                           "+SACK:11F0$", "+RESP:GTFRI$"})
        CHECK(!parse(bad).has_value());

    SECTION("Stream helpers");
    {
        CHECK_EQ(message_end("+ACK:GTHBD,1,2,,3,4$+RESP"), std::size_t{20});
        CHECK_EQ(message_end("+ACK:GTHBD,1,2"), std::size_t{0});
        CHECK(!is_binary("+RESP:GTFRI,270C03,1$"));
        CHECK(!is_binary("\r\n+RESP:GTFRI"));
        CHECK(is_binary(std::string{"+RSP\x01\x02\x03", 7}));
        CHECK(is_binary(std::string{"+EVT\xff", 5}));
    }

    SECTION("Times");
    {
        CHECK(parse_time("19700101000000") == 0);
        CHECK(parse_time("20261126081254") == 1795680774000LL);
        for (const char *bad: {"", "2026112608125", "202611260812540", "20261326081254", "20261126251254", "2026112608125x", "20260230000000"})
            CHECK(!parse_time(bad).has_value());
    }

    TEST_SUMMARY();
}
