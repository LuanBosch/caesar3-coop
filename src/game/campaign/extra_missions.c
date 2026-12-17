#include "extra_missions.h"

#include <string.h>

// The scenarios were made by the Augustus community and come with the Augustus source (res/maps).
// Their goals, requests and invasions are their makers'. The order goes from the gentlest to the
// hardest; the texts are what the co-op version adds, written from what each scenario holds.
static const extra_mission MISSIONS[] = {
    {
        "Asciburgium.map",
        "Asciburgium",
        "Limes Germanicum: a fort town in a bend of the Rhine.",
        "You rule as Caesar now, and Caesar's work is never done. The legions hold the Rhine, but a line of"
        " forts is not a province. Asciburgium is to become a town that the tribes across the river envy."
        "@PThe river bend holds good farmland, and the river gives fish. Clay, timber and iron are at hand."
        " Wine, oil and marble are not: the roads to Gaul bring them, at a price."
        "@PRome will ask for pottery, food, furniture and weapons, and for money more than once. The"
        " tribes stay quiet for a few years. Do not take that for peace."
    },
    {
        "Tripontium.map",
        "Tripontium",
        "A British frontier settlement, founded with very little money.",
        "Britannia is ours on the map and nowhere else. Tripontium, the place of three bridges, lies deep"
        " in land that the Britons still call their own. Their villages are within sight of the site."
        "@PThe treasury gives you 1,500 denarii and not a coin more, so the first houses must pay for the"
        " rest. Rome asks for marble, iron and timber almost at once."
        "@PThe first war band comes in the third year, and each one after it is larger. Build walls and"
        " raise legions early: the peace Rome expects here will not come by itself."
    },
    {
        "Brigantium.map",
        "Brigantium",
        "Conquest of fertile land: a wide peninsula on the coast of Hispania.",
        "Hispania feeds half the Empire, and this peninsula is the best of it: farmland, olive groves,"
        " vineyards, marble and iron, with the sea on three sides. The people who live here have not"
        " agreed to share it."
        "@PThere is room for a great city, and for more than one town. Ships sail to Roma and Capua;"
        " the roads lead to Carthago Nova and Tarraco."
        "@PRome asks for marble, timber, fruit and olives. Uprisings begin in the third year. The armies"
        " that follow grow with every year you wait, so do not leave the building of forts too late."
    },
    {
        "Berenice.map",
        "Berenice",
        "Gateway to the Orient: a desert port on the Red Sea for 12,000 people.",
        "Every caravan from the East ends at the Red Sea, and Berenice is where its goods take ship."
        " Rome wants a city here that is worthy of that trade: twelve thousand people in the desert."
        "@PWheat grows only around the oases. The sea gives fish; the hills give iron,"
        " marble and timber. Olives, oil, clay and much else arrive by ship or by camel, from Alexandria,"
        " Miletus, Damascus and beyond."
        "@PRome asks for marble, wheat and iron again and again. The desert tribes test you early and"
        " return in force. A city this large is a prize worth taking."
    },
    {
        "Rigomagus.mapx",
        "Rigomagus",
        "A Roman city on the far bank of the Rhine, in a narrow and rocky valley.",
        "Cross the Rhine and build a Roman city on its east bank. The river is wide and fast, and the"
        " valley is narrow: bridging it will cost time and money."
        "@PThe banks are fertile in places but too marshy for many farms. The river is full of fish, and"
        " that will feed your people. For wealth you depend on trade, and so close to hostile land the"
        " caravans charge a great deal for the journey. Make furniture and fine pottery, and remember"
        " the gods."
        "@PRome asks for tribute again and again, and wants to be very pleased with you before it calls"
        " the city a success. The Germanic tribes will defend this land to the last man."
    },
    {
        "River Frontier - Crusade over the Visochitsa.svx",
        "River Frontier",
        "Crusade over the Visochitsa: a valley where peace must be complete.",
        "The Visochitsa runs through hills that no Roman has governed. Rome wants more than a town"
        " here. It wants a province where nothing burns and nothing falls: perfect peace, and wealth"
        " to match."
        "@PThe valley gives wheat, fruit, fish, clay, timber, vines and iron. There are few neighbours"
        " to trade with, and some of them are far and costly to reach. Rome asks for wheat in growing"
        " loads, and for weapons and pottery."
        "@PThe tribes leave you alone for ten years. Then they come by the hundred. One building"
        " lost to them sets the peace back by years, so let none of them reach the town."
    },
    {
        "Portus_Ostiensis.map",
        "Portus Ostiensis",
        "A Port to the World: culture and peace count for more than size.",
        "All the grain of Rome passes through one harbour. You are to build it: a port to the world,"
        " with a lagoon for the ships and land enough for a city beside it."
        "@PRome does not count heads here. It asks for the finest culture in the Empire, great wealth"
        " and complete peace. Nearly everything can be grown or made on the spot; Roma and Capua are"
        " a short sail away."
        "@PRome asks for fish, timber, wheat and olives. Raiders come early and never stop for long,"
        " and for a peace like the one that is asked of you, not one building may fall to them."
    },
    {
        "Arabia_Petrea_Canyon_of_the_Gods.svx",
        "Arabia Petrea",
        "Canyon of the Gods: no enemy at all, and nothing less than a perfect city.",
        "Deep in the rock of Arabia lies a canyon that the caravans call the home of the gods. No army"
        " will find you here. Rome asks for something harder than a victory: a perfect city. Ten"
        " thousand people, and every rating at one hundred."
        "@PThe canyon gives vegetables, olives, clay, marble, stone and gold. Everything else comes by"
        " caravan. Five routes can be opened at once, and more follow as the years pass: to Alexandria,"
        " to Axum, and as far as India."
        "@PRome asks for timber and fruit, and for gold in loads that keep growing. Take your time:"
        " nothing hurries you here."
    },
    {
        "Godlike OasisV2.svx",
        "Godlike Oasis",
        "The last and hardest: 28 years, with raids and requests every year.",
        "This is the last of your missions, and the hardest. An oasis at the edge of the desert,"
        " twenty-eight years, and not a year of rest in them."
        "@PRome wants perfect prosperity, a deep peace and its own complete favour. Its requests come"
        " almost every year, and a year is all you get to answer each one: timber, iron, fish, clay,"
        " wheat, weapons, pottery."
        "@PEvery year also brings raiders to your gates or a call to send your legions to Rome's wars,"
        " a few men at first and more each time. The oasis has fish, wheat, clay, timber and iron. Marble, oil and wine must be bought, and the sea routes to Roma"
        " and Carthago cost a fortune to open. Govern as only a god could."
    },
};

#define NUM_MISSIONS ((int) (sizeof(MISSIONS) / sizeof(MISSIONS[0])))

int extra_missions_count(void)
{
    return NUM_MISSIONS;
}

const extra_mission *extra_missions_get(int index)
{
    return index >= 0 && index < NUM_MISSIONS ? &MISSIONS[index] : 0;
}

const extra_mission_file *extra_missions_file(int index)
{
    const extra_mission *mission = extra_missions_get(index);
    if (!mission) {
        return 0;
    }
    for (int i = 0; i < EXTRA_MISSION_FILE_COUNT; i++) {
        if (strcmp(EXTRA_MISSION_FILES[i].name, mission->file) == 0) {
            return &EXTRA_MISSION_FILES[i];
        }
    }
    return 0;
}

int extra_missions_is_saved_game(int index)
{
    const extra_mission *mission = extra_missions_get(index);
    if (!mission) {
        return 0;
    }
    size_t length = strlen(mission->file);
    return length > 4 && (strcmp(mission->file + length - 4, ".svx") == 0 ||
        strcmp(mission->file + length - 4, ".sav") == 0);
}
