// The achievements of the site are made for the European version of the game. This port is made from the USA version: the same variables
// lie at other addresses there, and objects have another size. So the conditions are translated when they arrive from the site, each time
// anew. Nothing of them is kept.
//
// Only what is proven is translated (docs/ACHIEVEMENTS.md). A condition with anything else in it gets an address that does not exist:
// rcheevos then takes the whole achievement out of the game. It cannot be earned, and never by mistake.
#pragma once
#include <string>
#include <vector>

struct EuropeanReport {
    int conditions = 0;                 // achievements and leaderboards that were looked at
    int left_out = 0;                   // of these: something in them is not known here
    std::vector<std::string> missing;   // the European addresses that are missing, each once, "9dbf8+28" = through a pointer
};

// Is this an answer of the site with conditions in it? Then `body` is changed. Returns whether it was one.
bool european_answer(std::string &body, EuropeanReport *report);
// One condition as rcheevos writes them. false = something in it is not known, `text` is then a condition that never works.
bool european_condition(std::string &text, EuropeanReport *report);
