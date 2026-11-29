#pragma once
#include <optional>
#include <string_view>

namespace soraxhook {
// One representative carrier per country. X only needs a plausible MCC/MNC and
// operator name for the "Connected via" source; this is not a carrier database.
struct CarrierProfile {
    std::string_view mcc;
    std::string_view mnc;
    std::string_view name;
};
struct CarrierEntry {
    std::string_view country;
    CarrierProfile profile;
};
inline constexpr CarrierEntry kCarriers[] = {
    {"us", {"310", "260", "T-Mobile"}},
    {"ca", {"302", "720", "Rogers Wireless"}},
    {"gb", {"234", "15", "Vodafone UK"}},
    {"de", {"262", "01", "Telekom.de"}},
    {"fr", {"208", "01", "Orange"}},
    {"es", {"214", "07", "Movistar"}},
    {"it", {"222", "01", "TIM"}},
    {"nl", {"204", "04", "Vodafone NL"}},
    {"be", {"206", "01", "Proximus"}},
    {"ch", {"228", "01", "Swisscom"}},
    {"at", {"232", "01", "A1"}},
    {"se", {"240", "07", "Tele2"}},
    {"no", {"242", "01", "Telenor"}},
    {"dk", {"238", "01", "TDC"}},
    {"fi", {"244", "05", "Elisa"}},
    {"pl", {"260", "01", "Plus"}},
    {"pt", {"268", "01", "Vodafone PT"}},
    {"ie", {"272", "01", "Vodafone IE"}},
    {"gr", {"202", "01", "Cosmote"}},
    {"cz", {"230", "01", "T-Mobile CZ"}},
    {"hu", {"216", "01", "Telenor HU"}},
    {"ro", {"226", "01", "Vodafone RO"}},
    {"ru", {"250", "01", "MTS"}},
    {"ua", {"255", "01", "Vodafone UA"}},
    {"tr", {"286", "01", "Turkcell"}},
    {"jp", {"440", "10", "NTT DOCOMO"}},
    {"kr", {"450", "05", "SK Telecom"}},
    {"cn", {"460", "00", "China Mobile"}},
    {"hk", {"454", "00", "CSL"}},
    {"tw", {"466", "92", "Chunghwa Telecom"}},
    {"sg", {"525", "01", "Singtel"}},
    {"au", {"505", "01", "Telstra"}},
    {"nz", {"530", "01", "Vodafone NZ"}},
    {"in", {"404", "45", "Airtel"}},
    {"id", {"510", "00", "Telkomsel"}},
    {"my", {"502", "19", "Celcom"}},
    {"th", {"520", "01", "AIS"}},
    {"vn", {"452", "01", "Viettel"}},
    {"ph", {"515", "02", "Globe"}},
    {"br", {"724", "06", "Vivo"}},
    {"mx", {"334", "020", "Telcel"}},
    {"ar", {"722", "310", "Claro"}},
    {"cl", {"730", "01", "Entel"}},
    {"co", {"732", "101", "Claro"}},
    {"pe", {"716", "10", "Claro"}},
    {"ae", {"424", "02", "Etisalat"}},
    {"sa", {"420", "01", "STC"}},
    {"il", {"425", "01", "Partner"}},
    {"eg", {"602", "01", "Orange Egypt"}},
    {"za", {"655", "01", "Vodacom"}},
    {"ng", {"621", "30", "MTN Nigeria"}},
    {"ke", {"639", "02", "Safaricom"}},
};
inline std::optional<CarrierProfile> FindCarrier(std::string_view country) {
    for (const auto& entry : kCarriers) {
        if (entry.country == country) return entry.profile;
    }
    return std::nullopt;
}
}
