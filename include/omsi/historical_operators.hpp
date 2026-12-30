#pragma once

// The company that ran a line in a given year, where that is known. The streets, the route and the
// timetable stay today's: OpenStreetMap's history only reaches back to September 2012 and no agency
// publishes its old timetables as GTFS, so a map "of 2007" is today's map with 2007's company on it --
// its name on the lines and on the depot the timetable's tours belong to.
//
// One entry so far, the one asked for: north-west Tuscany (Lucca and the Versilia, Pisa, Livorno,
// Prato, Pistoia, Massa-Carrara). CLAP (Lucca) and Lazzi ran it, from 2005 together as Vaibus (with
// C.lu.b); in 2012 they merged into CTT Nord, and on 1 November 2021 Autolinee Toscane took over the
// whole region. Add a region by adding its years here; nothing else needs to know.

#include <cctype>
#include <string>

namespace omsi::routegen {

namespace historical_detail {
[[nodiscard]] inline std::string lowered(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (const unsigned char c : s) out += static_cast<char>(std::tolower(c));
    return out;
}
[[nodiscard]] inline bool says(const std::string& haystack, const char* needle) {
    return haystack.find(needle) != std::string::npos;
}
} // namespace historical_detail

// "" when the year is 0 (today), out of range, or the place/company is not one whose history is known.
// op/network: what the line says today; place/cc: where it is ("Viareggio, Toscana", "IT"). A line of
// some other company in the same town is left alone: the place alone only counts when no company is named.
[[nodiscard]] inline std::string historical_operator(int year, const std::string& op, const std::string& network,
                                                     const std::string& place, const std::string& cc) {
    using namespace historical_detail;
    if (year < 1900 || year > 2100) return {};
    const std::string who = lowered(op + " " + network), where = lowered(place);
    const bool tuscany_company = says(who, "autolinee toscane") || says(who, "ctt nord") || says(who, "vaibus") ||
                                 says(who, "clap") || says(who, "lazzi") || says(who, "c.lu.b");
    const bool tuscany_place =
        (cc.empty() || cc == "IT") &&
        (says(where, "lucca") || says(where, "viareggio") || says(where, "versilia") || says(where, "forte dei marmi") ||
         says(where, "pietrasanta") || says(where, "camaiore") || says(where, "massarosa") || says(where, "torre del lago") ||
         says(where, "pisa") || says(where, "livorno") || says(where, "prato") || says(where, "pistoia") ||
         says(where, "massa") || says(where, "carrara") || says(where, "toscana") || says(where, "tuscany"));
    if (!tuscany_company && !(who.find_first_not_of(" ") == std::string::npos && tuscany_place)) return {};
    if (year < 2005) return "CLAP - Lazzi";
    if (year < 2012) return "Vaibus (CLAP - Lazzi)"; // 2005: CLAP, Lazzi and C.lu.b under one name
    if (year < 2022) return "CTT Nord";              // 2012: the merger; Autolinee Toscane from Nov 2021
    return "Autolinee Toscane";
}

// The depot group of ailists.cfg for that company and year: "CLAP_Lazzi_2007" (no spaces or brackets,
// which OMSI's timetable files do not take kindly to). "" when there is no historical company.
[[nodiscard]] inline std::string historical_depot_name(int year, const std::string& op, const std::string& network,
                                                       const std::string& place, const std::string& cc) {
    const std::string company = historical_operator(year, op, network, place, cc);
    if (company.empty()) return {};
    if (year < 2012) return "CLAP_Lazzi_" + std::to_string(year);
    std::string out;
    for (const char c : company) out += (c == ' ' ? '_' : c);
    return out + "_" + std::to_string(year);
}

} // namespace omsi::routegen
