#include "carrier_table.hpp"
#include "config.hpp"
#include <cassert>
#include <iostream>
#include <string>
using namespace soraxhook;
int main() {
    const auto defaults = ParseConfig("");
    assert(defaults.valid);
    assert(defaults.network_country == "us");
    assert(defaults.sim_country == "us");
    assert(defaults.spoof_carrier);
    assert(defaults.carrier_mcc.empty());
    assert(defaults.carrier_mnc.empty());
    assert(defaults.carrier_name.empty());

    assert(ParseConfig("# comment\n").valid);
    const auto simple = ParseConfig("network_country_iso: jp\n");
    assert(simple.valid && simple.network_country == "jp" && simple.sim_country == "jp");
    const auto upper = ParseConfig("network_country_iso: US # test\r\n");
    assert(upper.network_country == "us");
    const auto bom = ParseConfig("\xef\xbb\xbf---\nnetwork_country_iso: \"GB\" # hi\n");
    assert(bom.network_country == "gb" && bom.sim_country == "gb");
    const auto quote = ParseConfig("network_country_iso: 'de'\n");
    assert(quote.network_country == "de");
    const auto sim_only = ParseConfig("sim_country_iso: gb\n");
    assert(sim_only.valid && sim_only.network_country == "us" && sim_only.sim_country == "gb");
    const auto spoof_only = ParseConfig("spoof_carrier: false\n");
    assert(spoof_only.valid && !spoof_only.spoof_carrier);

    // Keep the shipped default file parseable as the schema evolves.
    const auto sample = ParseConfig(
        "# Reloaded when the X process starts. Lowercase two-letter country codes.\n"
        "network_country_iso: us\n"
        "# Defaults to network_country_iso when omitted.\n"
        "sim_country_iso: us\n"
        "# Rewrite MCC/MNC and operator names to match the configured countries.\n"
        "# Set false to leave the real carrier getters untouched.\n"
        "spoof_carrier: true\n"
        "# Optional explicit carrier override; mcc and mnc must be set together.\n"
        "# carrier_mcc: 310\n"
        "# carrier_mnc: 260\n"
        "# carrier_name: T-Mobile\n");
    assert(sample.valid && sample.network_country == "us" && sample.sim_country == "us" &&
           sample.spoof_carrier);

    const auto full = ParseConfig(
        "network_country_iso: jp\n"
        "sim_country_iso: 'GB'\n"
        "spoof_carrier: false\n"
        "carrier_mcc: 310\n"
        "carrier_mnc: 260\n"
        "carrier_name: \"Test Carrier\" # comment\n");
    assert(full.valid);
    assert(full.network_country == "jp");
    assert(full.sim_country == "gb");
    assert(!full.spoof_carrier);
    assert(full.carrier_mcc == "310");
    assert(full.carrier_mnc == "260");
    assert(full.carrier_name == "Test Carrier");

    const auto explicit_no_name = ParseConfig("carrier_mcc: 310\ncarrier_mnc: 260\n");
    assert(explicit_no_name.valid && explicit_no_name.carrier_name.empty());

    for (auto text : {
          "network_country_iso: USA",
          "network_country_iso:",
          "network_country_iso: u1",
          "network_country_iso: us\nnetwork_country_iso: jp",
          "sim_country_iso: USA",
          "spoof_carrier: yes",
          "carrier_mcc: 31",
          "carrier_mcc: 3100",
          "carrier_mnc: 2",
          "carrier_mnc: 2600",
          "carrier_mcc: 310",
          "carrier_name: Test",
          "carrier_mcc: 310\ncarrier_name: Test",
          "carrier_mcc: 310\ncarrier_mnc: 260\ncarrier_name:",
          "carrier_mcc: 310\ncarrier_mnc: 260\ncarrier_name: \"bad\n",
          "carrier_mcc: 310\ncarrier_mnc: 260\ncarrier_name: # comment",
          "other: jp",
          "network_country_iso: us#bad",
          "network_country_iso: [us]",
          "network_country_iso: \"jp\" trailing",
          "network_country_iso: 'jp",
          "network_country_iso: us\n---",
      }) {
        const auto result = ParseConfig(text);
        assert(!result.valid && result.network_country == "us" && result.sim_country == "us");
    }
    assert(!ParseConfig(std::string(4097, 'x')).valid);
    assert(!ParseConfig(std::string("a\0b", 3)).valid);
    assert(!ParseConfig("carrier_mcc: 310\ncarrier_mnc: 260\ncarrier_name: " +
                        std::string(65, 'a')).valid);

    const auto us = FindCarrier("us");
    assert(us && us->mcc == "310" && us->mnc == "260" && us->name == "T-Mobile");
    const auto gb = FindCarrier("gb");
    assert(gb && gb->mcc == "234" && gb->mnc == "15");
    assert(!FindCarrier("zz"));
    assert(!FindCarrier(""));

    assert(IsTarget("com.twitter.android", "/data/user/0/com.twitter.android"));
    assert(IsTarget("com.twitter.android:service", "/data/user/10/com.twitter.android"));
    assert(!IsTarget("com.twitter.android.fake", "/data/user/0/com.twitter.android.fake"));
    assert(!IsTarget("com.twitter.android", "/data/user/0/another.app"));
    assert(!IsTarget("system_server", ""));
    std::cout << "Config, carrier and process scope tests passed\n";
}
