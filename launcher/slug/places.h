// SPDX-License-Identifier: GPL-3.0-only
// Pick a mission in the launcher: every game's missions and the parts one can start from after the beginning, in order
// ("Part 2" is the first one). A part's name is shown behind its number ("Part 2: Market"), "" shows the number alone.
// A part's place in its list is also its number for slug-go's --from.
#pragma once
#include <string>
#include <vector>

namespace slug {
struct Places {
    const char *game;
    int boss; // The boss's number for --from, 0: this game has none
    std::vector<const char *> where; // Where each mission is (the names the Metal Slug Wiki has for the places, metalslug.fandom.com)
    std::vector<std::vector<const char *>> missions;
};

inline const std::vector<Places> kPlaces = {
    {"mslug", 4,
        {"Villeneuve Mt. System", "Ronbertburg City", "Käthehirt Valley", "Ridge 256", "Gerhardt City", "Straits of Traven"},
        {
            {"Beach wreck", "Stilt houses", "Shipwreck"}, // Mission 1: Part 2, Part 3, Part 4
            {"Harbor bridge", "Bridge restaurant", "Rooftops"},
            {"Metal door", "Rebel base", "Tank depot"},
            {"Mansion", "Canyon", "Gun hills"},
            {"Old street", "Parked cars", "Night street"},
            {"Steel bridge", "Broken bridge", "Rocky base"},
        }},
    {"mslug2", 4,
        {"Ajirabia", "Ajirabian Ruins", "Rebel Supply Train", "Sleepy Port", "New Godokin City", "Siberia"},
        {
            {"Market", "Old town", "Helicopters"},
            {"Mummy ruins", "Deeper ruins", "Tomb"},
            {"Tanks on the train", "Night train", "Jets"},
            {"Downtown", "Dry creek", "Shanty town"},
            {"Rooftops", "Subway tunnel", "Mutant sewers"},
            {"Front gate", "Rebel base", "Deep in the base"},
        }},
    {"mslugx", 4,
        {"Ajirabia", "Ajirabian Ruins", "Rebel Supply Train", "Sleepy Port", "New Godokin City", "Siberia"},
        {
            {"Market", "Old town", "Helicopters"},
            {"Mummy ruins", "Deeper ruins", "Tomb"},
            {"Trucks on the train", "Town at dusk", "Jets"},
            {"Downtown", "Wet creek", "Shanty town"},
            {"Main street", "Subway tunnel", "Mutant sewers"},
            {"Front gate", "Rebel base", "Deep in the base"},
        }},
    {"mslug3", 4,
        {"Pallas Island", "Airplane Crash Site", "Rebel's Secret Factory", "Desert Ruins", "Rebel Spaceport"},
        {
            {"Dense jungle", "Underwater trench", "Sunken ship"},
            {"Snowy cliffs", "Iceman cave", "Research site"},
            {"Underwater tunnel", "The factory", "The bridge"},
            {"Pyramid", "Old temple", "Mummy cave"},
            {"Forest", "Rugname shaft", "Organic hallway"},
        }},
    {"mslug4", 3,
        {"New Godokin City", "Gerhardt City Border", "Nepal", "Haunted Amusement Park", "Cargo Ship", "Amadeus Mainframe Base"},
        {
            {"Over the bridge", "Below the bridge"},
            {"Ridge 256"}, // (the game's second part is the same place as its first)
            {"Snowy valley", "Downwards incline"},
            {"Tomb", "Zombie town"},
            {"Hull", "Deck"},
            {"Downwards hallway", "Lower hallway"},
        }},
    {"mslug5", 3,
        {"Corridor of Fire", "Mountain Ridge", "New York City", "Australia", "Osaka"},
        {
            {"Temple entrance", "Corridor of fire"},
            {"Main base", "Upper walkway"},
            {"Parking lot", "Suspended scaffolds"},
            {"Bottom of the sea", "Underwater base"},
            {"Esaka station", "Dark stairs"},
        }},
    {"mslug6", 5,
        {"Africa", "African Forest", "Hong Kong", "San Francisco", "Invaders' Hive"},
        {
            {"Hills", "Cave"},
            {"Dark forest"},
            {"Downtown", "Warehouse", "Sewers"},
            {"City coast", "Bay"},
            {"Excavated tunnel", "Digging site", "Organic cave", "Chamber"},
        }},
    {"mslugxx", 0,
        {"Scrap Island Coast", "Scrap Island Coal Mine", "Underground Fortress", "Scrap Island Cliffs", "Scrap Island Ruins", "Scrap Island Mountains", "Scrap Island Volcano"},
        {
            {"Scrapyard", "Red scrapyard", "Scrap tunnel", "Scrap heap"},
            {"Mine", "Mine railway", "Giant robot"},
            {"Conveyor belt", "Silos", "Green sewer"},
            {"Waterfall", "Waterfall ruins", "Broken bridge"},
            {"Ruined castle", "Castle walls", "Fallen stairs", "Stone bridge", "Castle hall"},
            {"Snowfield", "Snowy forest", "Snow at sunset", "End of the snowfield"},
            {"Junk factory", "Junk conveyor", "Lava"},
        }},
};

inline const Places &PlacesOf(const std::string &game) {
    for (const Places &one : kPlaces)
        if (game == one.game) return one;
    return kPlaces.front();
}
} // namespace slug
