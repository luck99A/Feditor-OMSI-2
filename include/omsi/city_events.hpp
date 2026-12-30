#pragma once
// City events that close streets, by date: write 30/01/2027 and the map says where to detour for Viareggio's Carnival.
// The Carnival's corsi are worked out from Easter (Shrove Tuesday is 47 days before it), so any year answers; a few
// fixed feasts of Tuscany are in too. Dates can still move by the town's word: this is the calendar as it usually runs.
#include <cctype>
#include <cstdio>
#include <string>

namespace omsi::routegen {

struct CityEvent {
    std::string name;   // "Carnevale di Viareggio, 1° corso mascherato"
    std::string closed; // the streets that close
    std::string detour; // where the buses go instead
    [[nodiscard]] bool any() const { return !name.empty(); }
};

namespace city_events_detail {
inline std::string low(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
inline bool has(const std::string& hay, const char* needle) { return low(hay).find(needle) != std::string::npos; }
// days since 1970-01-01 (Howard Hinnant's civil calendar)
inline long days_of(int y, int m, int d) {
    y -= m <= 2;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153u * static_cast<unsigned>(m + (m > 2 ? -3 : 9)) + 2) / 5 + static_cast<unsigned>(d - 1);
    return era * 146097 + static_cast<long>(yoe) * 365 + static_cast<long>(yoe / 4 - yoe / 100 + doy) - 719468;
}
inline long easter(int y) { // Anonymous Gregorian computus, as a day number
    const int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
    const int h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7;
    const int m = (a + 11 * h + 22 * l) / 451, month = (h + l - 7 * m + 114) / 31, day = (h + l - 7 * m + 114) % 31 + 1;
    return days_of(y, month, day);
}
} // namespace city_events_detail

// "30/01/2027" (or 2027-01-30) and where the map is: the event that day, or none.
inline CityEvent city_event_for(const std::string& date, const std::string& place) {
    using namespace city_events_detail;
    int y = 0, m = 0, d = 0;
    if (std::sscanf(date.c_str(), "%d/%d/%d", &d, &m, &y) != 3 && std::sscanf(date.c_str(), "%d-%d-%d", &y, &m, &d) != 3) return {};
    if (y < 1900 || y > 2100 || m < 1 || m > 12 || d < 1 || d > 31) return {};
    const long day = days_of(y, m, d);

    if (has(place, "viareggio") || has(place, "versilia") || has(place, "torre del lago") || has(place, "lido di camaiore")) {
        const long shrove = easter(y) - 47; // Martedì Grasso
        struct Corso { long off; const char* what; const char* hour; };
        const Corso corsi[] = {{-10, "1° corso mascherato (apertura)", "16:00"}, {-5, "2° corso mascherato (Giovedì Grasso, notturno)", "17:00"},
                               {-2, "3° corso mascherato", "15:00"},           {0, "4° corso mascherato (Martedì Grasso)", "15:00"},
                               {5, "5° corso mascherato", "15:00"},            {11, "6° corso mascherato (chiusura)", "16:00"}};
        struct Rione { long off; const char* what; const char* closed; const char* detour; };
        const Rione rioni[] = {
            {-31, "Festival dei Rioni, Auditorium Enrico Caruso, Torre del Lago, dalle 16:00", "traffico serale verso il Gran Teatro Puccini",
             "deviare su Via Aurelia, capolinea alla stazione di Torre del Lago"},
            {-11, "Festa Rione Vecchia Viareggio, dalle 19:00", "Piazza Santa Maria, Piazza Manzoni e Via Regia chiuse la sera",
             "deviare su Via Garibaldi / Via Aurelia, fermate del centro soppresse la sera"},
            {-9, "Rione Carnevale Storico, \"Come un coriandolo\", Piazza Santa Maria dalle 19:00", "Piazza Santa Maria chiusa la sera",
             "deviare su Via Garibaldi / Via Aurelia"},
            {-8, "Festa bambini Rione Campo d'Aviazione, dalle 14:00", "Piazza della Fornace Landini e Via dei Lecci chiuse il pomeriggio",
             "deviare su Via Aurelia Sud, attenzione ai bambini in maschera"},
            {-4, "Festa Rione Darsena (CarnevalDarsena), Via Coppino dalle 19:00", "Via Coppino chiusa la sera, Darsena pedonale",
             "deviare su Via Marco Polo / Via Aurelia, niente Darsena la sera"},
            {-3, "Carnevalpolpettino, festa dei bambini in Via Coppino dalle 15:00", "Via Coppino chiusa il pomeriggio",
             "deviare su Via Marco Polo / Via Aurelia"},
            {-2, "Festa Rione Darsena dopo il corso, Via Coppino dalle 19:00", "Viali a Mare per il corso, poi Via Coppino chiusa la sera",
             "deviare all'interno: Via Aurelia e Via Marco Polo tutto il giorno"},
            {-1, "Festa Rione Darsena (CarnevalDarsena), Via Coppino dalle 19:00", "Via Coppino chiusa la sera, Darsena pedonale",
             "deviare su Via Marco Polo / Via Aurelia, niente Darsena la sera"},
            {1, "Festa bambini Rione Bicchio, Piazza dell'Amicizia dalle 14:30", "Piazza dell'Amicizia chiusa il pomeriggio",
             "deviare su Via Aurelia, attenzione ai bambini in maschera"},
            {2, "Festa Rione Centro, dalle 16:00", "Via Battisti, Via Fratti e Piazza Cavour chiuse il pomeriggio",
             "deviare su Via Aurelia / Viale Carducci"},
            {3, "Festa Rioni Terminetto e Migliarina, dalle 15:00", "parco del Circolo degli Amici della Migliarina e vie intorno chiuse il pomeriggio",
             "deviare su Via Aurelia Nord / Via di Montramito"},
        };
        for (const auto& r : rioni)
            if (day == shrove + r.off) return {std::string("Festa rionale: ") + r.what, r.closed, r.detour};
        for (const auto& c : corsi)
            if (day == shrove + c.off)
                return {"Carnevale di Viareggio, " + std::string(c.what) + ", ore " + c.hour,
                        "Viali a Mare chiusi (Viale Regina Margherita, Viale Carducci, Piazza Mazzini, Piazza Maria Luisa) da circa due ore prima",
                        "deviare all'interno: Via Aurelia (SS1) e Via Marco Polo / Via Nicola Pisano, fermate sul lungomare soppresse"};
    }
    if (has(place, "viareggio") || has(place, "versilia")) {
        const int weekday = static_cast<int>((day + 4) % 7); // 0 Sunday .. 4 Thursday, 6 Saturday
        if (weekday == 4 || weekday == 6)
            return {"Mercato settimanale di Viareggio (Piazza Cavour), mattina",
                    "bancarelle in Piazza Cavour e vie intorno, strade chiuse la mattina di mercato",
                    "deviare su Via Aurelia / Viale Carducci, fermate del centro spostate la mattina"};
        if ((m == 6 && d >= 15) || m == 7 || m == 8 || (m == 9 && d <= 15))
            return {"Stagione balneare in Versilia",
                    "traffico estivo sul lungomare, linee stagionali per gli stabilimenti balneari, parcheggi pieni",
                    "corse rinforzate sul lungomare, attenzione a pedoni e biciclette agli attraversamenti"};
        if ((m == 12 && d >= 8) || (m == 1 && d <= 6))
            return {"Festività natalizie a Viareggio",
                    "luminarie e addobbi in centro e sul lungomare, traffico da shopping la sera",
                    "deviare su Via Aurelia la sera, fermate del centro affollate"};
    }
    if ((has(place, "viareggio") || has(place, "versilia")) && d == 21)
        return {"Trasporto eccezionale notturno di una barca (cantieri di Viareggio)",
                "convoglio lentissimo di notte tra i cantieri della Darsena, Via Marco Polo e Via Aurelia, scorta con lampeggianti arancioni",
                "non sorpassare il convoglio: deviare su Via di Montramito / SS1 Variante Aurelia finché la barca non è passata"};
    if (has(place, "siena") && ((m == 7 && d == 2) || (m == 8 && d == 16)))
        return {"Palio di Siena", "Piazza del Campo e le vie del centro chiuse tutto il giorno",
                "deviare fuori le mura: Viale Toselli / Via Simone Martini e la tangenziale (SS674), capolinea alla stazione"};
    if (has(place, "pisa") && m == 6 && d == 16)
        return {"Luminara di San Ranieri (Pisa)", "Lungarni chiusi la sera",
                "deviare su Via Aurelia e Via Conte Fazio, niente lungarno"};
    if (has(place, "firenze") || has(place, "florence")) {
        if (m == 6 && d == 24)
            return {"San Giovanni, patrono di Firenze", "centro chiuso per il Calcio Storico e i fuochi la sera",
                    "deviare sui viali di circonvallazione, niente centro la sera"};
        if (day == easter(y))
            return {"Scoppio del Carro (Pasqua, Firenze)", "Piazza del Duomo e vie intorno chiuse la mattina",
                    "deviare sui viali, fermate del centro soppresse la mattina"};
    }
    if (has(place, "lucca") && m == 11 && d >= 1 && d <= 5)
        return {"Lucca Comics & Games", "centro storico dentro le mura chiuso ai mezzi",
                "deviare fuori le mura: Via delle Tagliate / Viale Carlo del Prete, capolinea alla stazione"};
    return {};
}

} // namespace omsi::routegen
