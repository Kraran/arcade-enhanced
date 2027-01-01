#include "core/achievements.h"

#include "core/atomic_file.h"
#include "core/berzerk.h"
#include "core/dkong.h"
#include "core/gorf.h"
#include "core/machine.h"
#include "core/phoenix.h"
#include "core/defender.h"
#include "core/frogger.h"
#include "core/scramble.h"
#include "core/shollow.h"
#include "core/spiders.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace ae {

const std::vector<Achievement>& achievements() {
    using M = Metric;
    constexpr bool kRun = false, kTotal = true;
    static const std::vector<Achievement> list = {
        {"inv_wave", "invaders", M::Levels, kRun, 1, "Première vague", "First wave",
         "Détruis une vague entière d'envahisseurs", "Destroy a whole wave of invaders"},
        {"inv_saucers", "invaders", M::Special, kRun, 3, "Chasse aux soucoupes", "Saucer hunt",
         "Abats 3 soucoupes en une partie", "Shoot down 3 saucers in one game"},
        {"inv_flawless", "invaders", M::Flawless, kRun, 2, "Intouchable", "Untouchable",
         "Nettoie 2 vagues de suite sans perdre de canon", "Clear 2 waves in a row without losing a cannon"},
        {"inv_score", "invaders", M::Score, kRun, 3000, "Tireur d'élite", "Sharpshooter",
         "Marque 3 000 points en une partie", "Score 3,000 points in one game"},
        {"inv_wave5", "invaders", M::Levels, kRun, 5, "Défenseur de la Terre", "Defender of Earth",
         "Détruis 5 vagues en une partie", "Destroy 5 waves in one game"},
        {"inv_total", "invaders", M::Kills, kTotal, 2000, "Exterminateur", "Exterminator",
         "Détruis 2 000 envahisseurs au total", "Destroy 2,000 invaders in all"},

        {"pac_maze", "pacman", M::Levels, kRun, 1, "Labyrinthe nettoyé", "Clean maze",
         "Termine un labyrinthe", "Clear a maze"},
        {"pac_feast", "pacman", M::Special, kRun, 1, "Grand festin", "Feast",
         "Mange les 4 fantômes avec une seule super-pastille", "Eat all 4 ghosts with a single power pellet"},
        {"pac_score", "pacman", M::Score, kRun, 10000, "Bon appétit", "Good appetite",
         "Marque 10 000 points en une partie", "Score 10,000 points in one game"},
        {"pac_flawless", "pacman", M::Flawless, kRun, 3, "Insaisissable", "Hard to catch",
         "Termine 3 labyrinthes de suite sans te faire attraper", "Clear 3 mazes in a row without being caught"},
        {"pac_maze7", "pacman", M::Levels, kRun, 7, "Marathonien", "Marathon runner",
         "Termine 7 labyrinthes en une partie", "Clear 7 mazes in one game"},
        {"pac_total", "pacman", M::Kills, kTotal, 300, "Chasseur de fantômes", "Ghost hunter",
         "Mange 300 fantômes au total", "Eat 300 ghosts in all"},

        {"gal_convoy", "galaxian", M::Levels, kRun, 1, "Convoi détruit", "Convoy destroyed",
         "Détruis un convoi entier", "Destroy a whole convoy"},
        {"gal_score", "galaxian", M::Score, kRun, 5000, "Pilote confirmé", "Seasoned pilot",
         "Marque 5 000 points en une partie", "Score 5,000 points in one game"},
        {"gal_flawless", "galaxian", M::Flawless, kRun, 2, "Vol parfait", "Perfect flight",
         "Détruis 2 convois de suite sans perdre de vaisseau", "Destroy 2 convoys in a row without losing a ship"},
        {"gal_convoy5", "galaxian", M::Levels, kRun, 5, "As du cosmos", "Space ace",
         "Détruis 5 convois en une partie", "Destroy 5 convoys in one game"},
        {"gal_score2", "galaxian", M::Score, kRun, 15000, "Légende galactique", "Galactic legend",
         "Marque 15 000 points en une partie", "Score 15,000 points in one game"},
        {"gal_total", "galaxian", M::Levels, kTotal, 50, "Vétéran des étoiles", "Star veteran",
         "Détruis 50 convois au total", "Destroy 50 convoys in all"},

        {"moon_dock", "mouncrst", M::Special, kRun, 1, "Contact !", "Contact!",
         "Réussis un amarrage", "Dock two stages"},
        {"moon_score", "mouncrst", M::Score, kRun, 10000, "En orbite", "In orbit",
         "Marque 10 000 points en une partie", "Score 10,000 points in one game"},
        {"moon_rocket", "mouncrst", M::Feat, kRun, 1, "Fusée complète", "Whole rocket",
         "Assemble les 3 étages de la fusée", "Put the rocket's 3 stages together"},
        {"moon_dock3", "mouncrst", M::Special, kRun, 3, "Maître de l'amarrage", "Docking master",
         "Réussis 3 amarrages en une partie", "Dock 3 times in one game"},
        {"moon_score2", "mouncrst", M::Score, kRun, 30000, "Conquête lunaire", "Moon conquest",
         "Marque 30 000 points en une partie", "Score 30,000 points in one game"},
        {"moon_total", "mouncrst", M::Special, kTotal, 25, "Ingénieur spatial", "Space engineer",
         "Réussis 25 amarrages au total", "Dock 25 times in all"},

        {"dk_stage", "dkong", M::Levels, kRun, 1, "Première ascension", "First climb",
         "Termine un écran", "Clear a screen"},
        {"dk_hammer", "dkong", M::Kills, kRun, 5, "Coup de marteau", "Hammer time",
         "Écrase 5 obstacles au marteau en une partie", "Smash 5 obstacles with the hammer in one game"},
        {"dk_kong", "dkong", M::Special, kRun, 1, "La chute de Kong", "Kong's fall",
         "Retire tous les rivets et fais tomber Kong", "Pull out every rivet and bring Kong down"},
        {"dk_flawless", "dkong", M::Flawless, kRun, 4, "Sans une égratignure", "Not a scratch",
         "Termine 4 écrans de suite sans perdre de vie", "Clear 4 screens in a row without losing a life"},
        {"dk_score", "dkong", M::Score, kRun, 50000, "Héros du chantier", "Hero of the site",
         "Marque 50 000 points en une partie", "Score 50,000 points in one game"},
        {"dk_total", "dkong", M::Kills, kTotal, 200, "Démolisseur", "Wrecker",
         "Écrase 200 obstacles au marteau au total", "Smash 200 obstacles with the hammer in all"},

        {"glg_stage", "galaga", M::Levels, kRun, 3, "Premiers essaims", "First swarms",
         "Termine 3 niveaux en une partie", "Clear 3 stages in one game"},
        {"glg_dual", "galaga", M::Special, kRun, 1, "Double puissance", "Double power",
         "Délivre ton chasseur capturé et joue avec deux chasseurs", "Free your captured fighter and play with two"},
        {"glg_score", "galaga", M::Score, kRun, 30000, "Chasseur d'élite", "Elite fighter",
         "Marque 30 000 points en une partie", "Score 30,000 points in one game"},
        {"glg_flawless", "galaga", M::Flawless, kRun, 5, "Insubmersible", "Unsinkable",
         "Termine 5 niveaux de suite sans perdre de chasseur", "Clear 5 stages in a row without losing a fighter"},
        {"glg_stage12", "galaga", M::Levels, kRun, 12, "Au bout de la galaxie", "Edge of the galaxy",
         "Termine 12 niveaux en une partie", "Clear 12 stages in one game"},
        {"glg_total", "galaga", M::Levels, kTotal, 100, "Gardien de la galaxie", "Galaxy keeper",
         "Termine 100 niveaux au total", "Clear 100 stages in all"},

        {"phx_birds", "phoenix", M::Kills, kRun, 30, "Chasse ouverte", "Open season",
         "Abats 30 oiseaux en une partie", "Shoot down 30 birds in one game"},
        {"phx_mother", "phoenix", M::Special, kRun, 1, "Vaisseau mère abattu", "Mothership down",
         "Détruis le vaisseau mère", "Destroy the mothership"},
        {"phx_score", "phoenix", M::Score, kRun, 10000, "Plumes brûlées", "Burnt feathers",
         "Marque 10 000 points en une partie", "Score 10,000 points in one game"},
        {"phx_mother2", "phoenix", M::Special, kRun, 2, "Jamais deux sans toi", "Twice as good",
         "Détruis 2 vaisseaux mères en une partie", "Destroy 2 motherships in one game"},
        {"phx_score2", "phoenix", M::Score, kRun, 30000, "Renaître de ses cendres", "Risen from the ashes",
         "Marque 30 000 points en une partie", "Score 30,000 points in one game"},
        {"phx_total", "phoenix", M::Kills, kTotal, 1000, "Terreur des volières", "Aviary terror",
         "Abats 1 000 oiseaux au total", "Shoot down 1,000 birds in all"},

        {"gorf_mission", "gorf", M::Levels, kRun, 3, "Mission accomplie", "Mission accomplished",
         "Réussis 3 missions en une partie", "Complete 3 missions in one game"},
        {"gorf_flagship", "gorf", M::Special, kRun, 1, "Promotion", "Promotion",
         "Détruis le vaisseau amiral et monte en grade", "Destroy the flagship and rise in rank"},
        {"gorf_score", "gorf", M::Score, kRun, 10000, "Défense spatiale", "Space defence",
         "Marque 10 000 points en une partie", "Score 10,000 points in one game"},
        {"gorf_flawless", "gorf", M::Flawless, kRun, 4, "Pilote d'exception", "Exceptional pilot",
         "Réussis 4 missions de suite sans perdre de vaisseau", "Complete 4 missions in a row without losing a ship"},
        {"gorf_flagship2", "gorf", M::Special, kRun, 2, "Haut gradé", "High ranking",
         "Détruis 2 vaisseaux amiraux en une partie", "Destroy 2 flagships in one game"},
        {"gorf_total", "gorf", M::Levels, kTotal, 100, "Longue carrière", "Long career",
         "Réussis 100 missions au total", "Complete 100 missions in all"},

        {"sp_kills", "spiders", M::Special, kRun, 50, "Coup de balai", "Clean sweep",
         "Abats 50 araignées en une partie", "Shoot down 50 spiders in one game"},
        {"sp_waves", "spiders", M::Levels, kRun, 3, "Nettoyage de printemps", "Spring cleaning",
         "Nettoie 3 vagues en une partie", "Clear 3 waves in one game"},
        {"sp_extra", "spiders", M::Extra, kRun, 1, "Renfort", "Reinforcements",
         "Gagne un vaisseau bonus", "Earn a bonus ship"},
        {"sp_flawless", "spiders", M::Flawless, kRun, 3, "Sans se faire piquer", "Not a single bite",
         "Nettoie 3 vagues de suite sans perdre de vaisseau", "Clear 3 waves in a row without losing a ship"},
        {"sp_score", "spiders", M::Score, kRun, 10000, "Même pas peur", "Not even scared",
         "Marque 10 000 points en une partie", "Score 10,000 points in one game"},
        {"sp_total", "spiders", M::Special, kTotal, 1000, "Arachnophobe", "Arachnophobe",
         "Abats 1 000 araignées au total", "Shoot down 1,000 spiders in all"},

        {"sh_satan", "shollow", M::Special, kRun, 1, "Vade retro", "Get behind me",
         "Abats Satan", "Shoot down Satan"},
        {"sh_flags", "shollow", M::Levels, kRun, 5, "Drapeaux au vent", "Flags in the wind",
         "Gagne 5 drapeaux en une partie", "Win 5 flags in one game"},
        {"sh_bridge", "shollow", M::Feat, kRun, 1, "Le pont du diable", "The devil's bridge",
         "Termine le pont et passe chez Satan", "Finish the bridge and cross into Satan's land"},
        {"sh_flawless", "shollow", M::Flawless, kRun, 3, "À l'épreuve du feu", "Fireproof",
         "Gagne 3 drapeaux de suite sans perdre de vaisseau", "Win 3 flags in a row without losing a ship"},
        {"sh_score", "shollow", M::Score, kRun, 25000, "Un feu d'enfer", "Hell for leather",
         "Marque 25 000 points en une partie", "Score 25,000 points in one game"},
        {"sh_total", "shollow", M::Kills, kTotal, 1000, "Exorciste", "Exorcist",
         "Abats 1 000 démons au total", "Shoot down 1,000 demons in all"},

        {"sc_sectors", "scramble", M::Levels, kRun, 2, "Rase-mottes", "Hedge-hopping",
         "Passe 2 secteurs en une partie", "Get past 2 sectors in one game"},
        {"sc_hits", "scramble", M::Kills, kRun, 50, "Tapis de bombes", "Carpet bombing",
         "Détruis 50 cibles en une partie", "Destroy 50 targets in one game"},
        {"sc_score", "scramble", M::Score, kRun, 10000, "Décollage immédiat", "Scramble!",
         "Marque 10 000 points en une partie", "Score 10,000 points in one game"},
        {"sc_flawless", "scramble", M::Flawless, kRun, 3, "Pas une éraflure", "Not a scratch",
         "Passe 3 secteurs de suite sans perdre de vaisseau", "Get past 3 sectors in a row without losing a ship"},
        {"sc_base", "scramble", M::Special, kRun, 1, "Mission remplie", "Job done",
         "Détruis la base ennemie", "Destroy the enemy base"},
        {"sc_total", "scramble", M::Feat, kTotal, 500, "Le plein, s'il te plaît", "Fill her up",
         "Détruis 500 réservoirs au total", "Destroy 500 fuel tanks in all"},

        {"fr_homes", "frogger", M::Levels, kRun, 1, "Famille au complet", "Full house",
         "Remplis les 5 abris", "Fill the 5 homes"},
        {"fr_flies", "frogger", M::Feat, kRun, 3, "Gobe-mouches", "Flycatcher",
         "Gobe 3 mouches en une partie", "Eat 3 flies in one game"},
        {"fr_lady", "frogger", M::Special, kRun, 1, "En bonne compagnie", "In good company",
         "Ramène une grenouille amie à l'abri", "Bring a lady frog home"},
        {"fr_score", "frogger", M::Score, kRun, 10000, "Bond en avant", "Leap forward",
         "Marque 10 000 points en une partie", "Score 10,000 points in one game"},
        {"fr_flawless", "frogger", M::Flawless, kRun, 2, "Regarde bien des deux côtés", "Look both ways",
         "Remplis 2 fois de suite les 5 abris sans perdre de grenouille", "Fill the 5 homes twice in a row without losing a frog"},
        {"fr_total", "frogger", M::Kills, kTotal, 200, "Passeur de grenouilles", "Frog ferry",
         "Ramène 200 grenouilles à l'abri au total", "Bring 200 frogs home in all"},

        {"df_waves", "defender", M::Levels, kRun, 3, "Première ligne", "Front line",
         "Repousse 3 vagues en une partie", "Hold off 3 waves in one game"},
        {"df_rescue", "defender", M::Feat, kRun, 3, "Rattrapé au vol", "Good catch",
         "Rattrape 3 humains en pleine chute en une partie", "Catch 3 falling humans in one game"},
        {"df_score", "defender", M::Score, kRun, 15000, "Temple de la renommée", "Hall of fame",
         "Marque 15 000 points en une partie", "Score 15,000 points in one game"},
        {"df_pods", "defender", M::Special, kRun, 3, "Boîte de Pandore", "Pandora's box",
         "Détruis 3 nacelles en une partie", "Destroy 3 pods in one game"},
        {"df_flawless", "defender", M::Flawless, kRun, 2, "Sans faille", "Watertight",
         "Repousse 2 vagues de suite sans perdre de vaisseau", "Hold off 2 waves in a row without losing a ship"},
        {"df_total", "defender", M::Kills, kTotal, 1000, "Défenseur de l'humanité", "Defender of mankind",
         "Détruis 1 000 ennemis au total", "Destroy 1,000 enemies in all"},

        {"bz_rooms", "berzerkf", M::Levels, kRun, 5, "Évasion", "Escape",
         "Traverse 5 salles en une partie", "Get through 5 rooms in one game"},
        {"bz_robots", "berzerkf", M::Kills, kRun, 40, "Tas de ferraille", "Scrap heap",
         "Vois 40 robots détruits en une partie", "See 40 robots destroyed in one game"},
        {"bz_extra", "berzerkf", M::Extra, kRun, 1, "Une vie de plus", "One more life",
         "Gagne une vie bonus", "Earn a bonus life"},
        {"bz_flawless", "berzerkf", M::Flawless, kRun, 10, "Fantôme du labyrinthe", "Ghost of the maze",
         "Traverse 10 salles de suite sans mourir", "Get through 10 rooms in a row without dying"},
        {"bz_score", "berzerkf", M::Score, kRun, 10000, "Cauchemar d'Otto", "Otto's nightmare",
         "Marque 10 000 points en une partie", "Score 10,000 points in one game"},
        {"bz_total", "berzerkf", M::Kills, kTotal, 1000, "Ferrailleur", "Scrap dealer",
         "Vois 1 000 robots détruits au total", "See 1,000 robots destroyed in all"},

        {"ast_rocks", "astdelux", M::Kills, kRun, 50, "Casseur de cailloux", "Rock breaker",
         "Vois 50 astéroïdes détruits en une partie", "See 50 asteroids destroyed in one game"},
        {"ast_saucer", "astdelux", M::Special, kRun, 1, "Soucoupe volatilisée", "Saucer blown away",
         "Vois une soucoupe détruite", "See a saucer destroyed"},
        {"ast_survive", "astdelux", M::Survive, kRun, 180, "Survivant", "Survivor",
         "Tiens 3 minutes sans perdre de vaisseau", "Last 3 minutes without losing a ship"},
        {"ast_extra", "astdelux", M::Extra, kRun, 1, "Renforts", "Reinforcements",
         "Gagne un vaisseau bonus", "Earn a bonus ship"},
        {"ast_score", "astdelux", M::Score, kRun, 25000, "Maître du champ", "Master of the field",
         "Marque 25 000 points en une partie", "Score 25,000 points in one game"},
        {"ast_total", "astdelux", M::Kills, kTotal, 2000, "Poussière d'étoiles", "Stardust",
         "Vois 2 000 astéroïdes détruits au total", "See 2,000 asteroids destroyed in all"},

        {"ll_land", "llander", M::Levels, kRun, 1, "Un petit pas", "One small step",
         "Pose le module sur la Lune", "Land the module on the Moon"},
        {"ll_soft", "llander", M::Special, kRun, 1, "Tout en douceur", "Soft touch",
         "Réussis un atterrissage parfait", "Make a perfect landing"},
        {"ll_flawless", "llander", M::Flawless, kRun, 3, "Main sûre", "Steady hand",
         "Réussis 3 atterrissages de suite sans t'écraser", "Land 3 times in a row without crashing"},
        {"ll_score", "llander", M::Score, kRun, 500, "Pilote d'essai", "Test pilot",
         "Marque 500 points en une partie", "Score 500 points in one game"},
        {"ll_land10", "llander", M::Levels, kRun, 10, "Navette régulière", "Shuttle service",
         "Réussis 10 atterrissages en une partie", "Land 10 times in one game"},
        {"ll_total", "llander", M::Levels, kTotal, 50, "Habitant de la Lune", "Moon dweller",
         "Réussis 50 atterrissages au total", "Land 50 times in all"},
    };
    return list;
}

std::vector<const Achievement*> achievements_of(std::string_view game) {
    std::vector<const Achievement*> out;
    for (const Achievement& a : achievements())
        if (game == a.game) out.push_back(&a);
    return out;
}

bool metric_label(std::string_view game, Metric m, const char*& fr, const char*& en) {
    struct Label {
        const char* game;
        Metric metric;
        const char *fr, *en;
    };
    static const Label labels[] = {
        {"invaders", Metric::Kills, "Envahisseurs détruits", "Invaders destroyed"},
        {"invaders", Metric::Special, "Soucoupes abattues", "Saucers shot down"},
        {"invaders", Metric::Levels, "Vagues nettoyées", "Waves cleared"},
        {"pacman", Metric::Kills, "Fantômes mangés", "Ghosts eaten"},
        {"pacman", Metric::Special, "Quatre fantômes d'affilée", "Four ghosts in a row"},
        {"pacman", Metric::Levels, "Labyrinthes terminés", "Mazes cleared"},
        {"galaxian", Metric::Levels, "Convois détruits", "Convoys destroyed"},
        {"mouncrst", Metric::Special, "Amarrages réussis", "Dockings"},
        {"mouncrst", Metric::Feat, "Fusées complètes", "Whole rockets"},
        {"dkong", Metric::Levels, "Écrans terminés", "Screens cleared"},
        {"dkong", Metric::Kills, "Obstacles écrasés", "Obstacles smashed"},
        {"dkong", Metric::Special, "Chutes de Kong", "Kong's falls"},
        {"galaga", Metric::Levels, "Niveaux terminés", "Stages cleared"},
        {"galaga", Metric::Special, "Chasseurs délivrés", "Fighters freed"},
        {"phoenix", Metric::Kills, "Oiseaux abattus", "Birds shot down"},
        {"phoenix", Metric::Special, "Vaisseaux mères détruits", "Motherships destroyed"},
        {"gorf", Metric::Levels, "Missions accomplies", "Missions completed"},
        {"gorf", Metric::Special, "Vaisseaux amiraux détruits", "Flagships destroyed"},
        // (Kills has always been the cocoons, in the files already written.)
        {"spiders", Metric::Kills, "Cocons détruits", "Cocoons destroyed"},
        {"spiders", Metric::Special, "Araignées abattues", "Spiders shot down"},
        {"spiders", Metric::Levels, "Vagues nettoyées", "Waves cleared"},
        {"shollow", Metric::Kills, "Démons abattus", "Demons shot down"},
        {"shollow", Metric::Special, "Victoires sur Satan", "Wins over Satan"},
        {"shollow", Metric::Levels, "Drapeaux gagnés", "Flags won"},
        {"shollow", Metric::Feat, "Ponts franchis", "Bridges crossed"},
        {"scramble", Metric::Kills, "Cibles détruites", "Targets destroyed"},
        {"scramble", Metric::Feat, "Réservoirs détruits", "Fuel tanks destroyed"},
        {"scramble", Metric::Levels, "Secteurs passés", "Sectors passed"},
        {"scramble", Metric::Special, "Bases détruites", "Bases destroyed"},
        {"defender", Metric::Kills, "Ennemis détruits", "Enemies destroyed"},
        {"defender", Metric::Special, "Nacelles détruites", "Pods destroyed"},
        {"defender", Metric::Feat, "Humains rattrapés", "Humans caught"},
        {"defender", Metric::Levels, "Vagues repoussées", "Waves held off"},
        {"frogger", Metric::Kills, "Grenouilles à l'abri", "Frogs brought home"},
        {"frogger", Metric::Feat, "Mouches gobées", "Flies eaten"},
        {"frogger", Metric::Special, "Grenouilles amies raccompagnées", "Lady frogs brought home"},
        {"frogger", Metric::Levels, "Niveaux terminés", "Stages cleared"},
        {"berzerkf", Metric::Kills, "Robots détruits", "Robots destroyed"},
        {"berzerkf", Metric::Levels, "Salles traversées", "Rooms crossed"},
        {"astdelux", Metric::Kills, "Astéroïdes détruits", "Asteroids destroyed"},
        {"astdelux", Metric::Special, "Soucoupes détruites", "Saucers destroyed"},
        {"llander", Metric::Levels, "Atterrissages réussis", "Landings"},
        {"llander", Metric::Special, "Atterrissages parfaits", "Perfect landings"},
        {"llander", Metric::Deaths, "Modules écrasés", "Modules crashed"},
    };
    for (const Label& l : labels)
        if (game == l.game && m == l.metric) {
            fr = l.fr;
            en = l.en;
            return true;
        }
    if (m != Metric::Deaths) return false;
    fr = "Vies perdues";
    en = "Lives lost";
    return true;
}

// ---------------------------------------------------------------- record

int64_t GameRecord::progress(const Achievement& a) const {
    if (unlocked(a)) return a.target;
    const size_t m = size_t(a.metric);
    const int64_t v = a.total ? total[m] : a.metric == Metric::Score ? best : top[m];
    return std::clamp<int64_t>(v, 0, a.target);
}

int GameRecord::done_count(std::string_view game) const {
    int n = 0;
    for (const Achievement& a : achievements())
        if (game == a.game && unlocked(a)) ++n;
    return n;
}

namespace {
// The metrics' names in the file, in the order of the enum: never changed.
constexpr const char* kMetricNames[kMetricCount] = {"score",   "kills", "levels",  "flawless", "special",
                                                    "feat",    "extra", "survive", "deaths"};
} // namespace

std::string GameRecord::serialize() const {
    std::ostringstream out;
    out << "version 1\n";
    out << "seconds " << int64_t(seconds) << "\n";
    out << "games " << games << "\n";
    out << "runs " << runs << "\n";
    out << "best " << best << "\n";
    for (int m = 0; m < kMetricCount; ++m)
        if (total[size_t(m)] || top[size_t(m)])
            out << "count " << kMetricNames[m] << ' ' << total[size_t(m)] << ' ' << top[size_t(m)] << "\n";
    for (const auto& [id, day] : done) out << "done " << id << ' ' << day << "\n";
    return out.str();
}

void GameRecord::parse(const std::string& text) {
    *this = {};
    std::istringstream in(text);
    std::string line;
    auto number = [](std::istringstream& ls) {
        int64_t v = 0;
        return ls >> v ? std::max<int64_t>(v, 0) : int64_t(0);
    };
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string key;
        if (!(ls >> key)) continue;
        if (key == "seconds") seconds = double(number(ls));
        else if (key == "games") games = int(std::min<int64_t>(number(ls), 1'000'000'000));
        else if (key == "runs") runs = number(ls);
        else if (key == "best") best = number(ls);
        else if (key == "count") {
            std::string name;
            ls >> name;
            for (int m = 0; m < kMetricCount; ++m)
                if (name == kMetricNames[m]) {
                    total[size_t(m)] = number(ls);
                    top[size_t(m)] = number(ls);
                }
        } else if (key == "done") {
            std::string id, day;
            if (ls >> id) {
                ls >> day;
                done[id] = day;
            }
        }
    }
}

bool GameRecord::load(const std::filesystem::path& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::ostringstream s;
    s << f.rdbuf();
    parse(s.str());
    return true;
}

bool GameRecord::save(const std::filesystem::path& path) const { return write_file_atomic(path, serialize()); }

// ---------------------------------------------------------------- tracker

namespace {
constexpr int kSettle = 60; // about a second
}

void PlayTracker::reset() { *this = {}; }

void PlayTracker::resync(const Board& b) {
    running_ = b.game_running();
    valid_ = false;
    landing_wait_ = 0;
    flying_ = false; // the score of the moment is the next landing's base
    if (std::string_view(b.info().id) == "invaders") {
        port3_ = static_cast<const Machine&>(b).sound_port3();
        port5_ = static_cast<const Machine&>(b).sound_port5();
    }
    pac_.reset();
    gal_.reset();
    galaga_.reset();
    ast_.reset();
    lander_.reset();
}

PlayTracker::Events PlayTracker::watch(const Board& b) {
    Events ev;
    const std::string_view id = b.info().id;
    auto add = [&](Metric m, int n = 1) { ev.add[size_t(m)] += n; };
    // A level counter of the game's one higher than at the last frame.
    auto level = [&](int now, int first) {
        if (valid_ && settle_ == 0 && now == level_ + 1 && level_ >= first) add(Metric::Levels);
        level_ = now;
    };
    if (id == "invaders") {
        const auto& m = static_cast<const Machine&>(b);
        // Sound port 3: bit 2 the cannon blows up, bit 3 an invader; port 5: bit 4 the saucer hit.
        for (const SoundEvent& e : m.sound_events()) {
            uint8_t& last = e.port == 3 ? port3_ : port5_;
            const uint8_t rise = uint8_t(e.value & ~last);
            if (e.port == 3 && (rise & 0x04)) ev.death = true;
            if (e.port == 3 && (rise & 0x08)) add(Metric::Kills);
            if (e.port == 3 && (rise & 0x10)) add(Metric::Extra);
            if (e.port == 5 && (rise & 0x10)) add(Metric::Special);
            last = e.value;
        }
        const int left = m.peek(0x2082); // the invaders left in the wave
        if (valid_ && settle_ == 0 && left == 0 && level_ > 0) add(Metric::Levels);
        level_ = left;
    } else if (id == "pacman") {
        const auto& p = static_cast<const PacMan&>(b);
        const auto e = pac_.update(p);
        ev.death = e.death;
        if (e.ghost_eaten) {
            add(Metric::Kills);
            if (p.peek(PacMan::kGhostsEaten) == 4) add(Metric::Special);
        }
        if (e.extra_life) add(Metric::Extra);
        level(p.peek(0x4E13), 0); // mazes cleared
    } else if (id == "galaxian" || id == "mouncrst") {
        const auto& g = static_cast<const Galaxian&>(b);
        const auto e = gal_.update(g);
        ev.death = e.death;
        if (e.extra_life) add(Metric::Extra);
        if (g.moon_cresta()) {
            if (valid_ && g.docked_at() >= 0 && g.docked_at() != docked_) add(Metric::Special);
            docked_ = g.docked_at();
            // The mask is empty while the rocket is out of sight: the last one is kept.
            if (const int mask = g.rocket_stage_mask()) {
                if (valid_ && settle_ == 0 && mask == 7 && mask_ != 7) add(Metric::Feat);
                mask_ = mask;
            }
        } else {
            level(g.peek(0x421B), 1); // the convoy's number
        }
    } else if (id == "dkong") {
        const auto& e = static_cast<const DonkeyKong&>(b).events();
        ev.death = e.death;
        if (e.stage_won) add(Metric::Levels);
        if (e.smash) add(Metric::Kills);
        if (e.kong_falls) add(Metric::Special);
        if (e.extra_life) add(Metric::Extra);
    } else if (id == "galaga") {
        const auto& g = static_cast<const Galaga&>(b);
        const auto e = galaga_.update(g);
        ev.death = e.death;
        if (e.extra_life) add(Metric::Extra);
        level(g.peek(0x9821), 1); // the stage's number
        // Two fighters side by side on the player's line.
        const Galaga::Placement pl = g.placement();
        int fighters = 0;
        for (int i = 0; i < 64; ++i) {
            const size_t k = size_t(i);
            if ((g.peek(uint16_t(0x8B80 + 2 * i)) & 0x7F) < 8 && (g.peek(uint16_t(0x8B81 + 2 * i)) & 0x3F) == 9 &&
                !(g.peek(uint16_t(0x9B80 + 2 * i)) & 0x0C) && int(pl.x[k]) == 257 && pl.y[k] > -8.0 && pl.y[k] < 216.0)
                ++fighters;
        }
        const bool dual = fighters >= 2;
        if (valid_ && settle_ == 0 && dual && !dual_) add(Metric::Special);
        // Kept while the fighters are out of sight, between two stages.
        if (fighters > 0) dual_ = dual;
    } else if (id == "phoenix") {
        const auto& e = static_cast<const Phoenix&>(b).events();
        ev.death = e.death;
        if (e.bird_hit) add(Metric::Kills);
        if (e.mothership) add(Metric::Special);
        if (e.extra_life) add(Metric::Extra);
    } else if (id == "gorf") {
        const auto& e = static_cast<const Gorf&>(b).events();
        ev.death = e.death;
        if (e.mission_won) add(Metric::Levels);
        if (e.flagship) add(Metric::Special);
        if (e.extra_life) add(Metric::Extra);
    } else if (id == "spiders") {
        const auto& e = static_cast<const Spiders&>(b).events();
        ev.death = e.death;
        add(Metric::Kills, e.cocoons);
        add(Metric::Special, e.spiders);
        if (e.wave) add(Metric::Levels);
        if (e.extra_life) add(Metric::Extra);
    } else if (id == "shollow") {
        const auto& e = static_cast<const SatansHollow&>(b).events();
        ev.death = e.death;
        add(Metric::Kills, e.demons);
        add(Metric::Special, e.satans);
        if (e.flag) add(Metric::Levels);
        if (e.crossed) add(Metric::Feat);
        if (e.extra_life) add(Metric::Extra);
    } else if (id == "scramble") {
        const auto& e = static_cast<const Scramble&>(b).events();
        ev.death = e.death;
        add(Metric::Kills, e.hits);
        add(Metric::Feat, e.tanks);
        if (e.sector) add(Metric::Levels);
        if (e.base) add(Metric::Special);
        if (e.extra_life) add(Metric::Extra);
    } else if (id == "frogger") {
        const auto& e = static_cast<const Frogger&>(b).events();
        ev.death = e.death;
        add(Metric::Kills, e.homes);
        add(Metric::Feat, e.flies);
        add(Metric::Special, e.ladies);
        if (e.level) add(Metric::Levels);
        if (e.extra_life) add(Metric::Extra);
    } else if (id == "defender") {
        const auto& e = static_cast<const Defender&>(b).events();
        ev.death = e.death;
        add(Metric::Kills, e.kills);
        add(Metric::Special, e.pods);
        add(Metric::Feat, e.rescued);
        if (e.wave) add(Metric::Levels);
        if (e.extra_life) add(Metric::Extra);
    } else if (id == "berzerkf") {
        const auto& z = static_cast<const Berzerk&>(b);
        const auto& e = z.events();
        ev.death = e.death;
        if (e.robot_hit) add(Metric::Kills);
        // (Not as the two players' counters are swapped, before the first bonus at 5000.)
        if (e.extra_life && z.score(z.current_player()) >= 5000) add(Metric::Extra);
        // Out by a door: from the room's edge, the player's place jumps to
        // the next room's (as BerzerkFx::track_rooms).
        const int x = z.peek(Berzerk::kPlayerX), y = z.peek(Berzerk::kPlayerY), lives = z.lives();
        const bool jump = std::abs(x - x_) > 20 || std::abs(y - y_) > 20;
        const bool edge = y_ >= 180 || y_ <= 12 || x_ >= 228 || x_ <= 12;
        if (valid_ && jump && edge && lives == lives_) add(Metric::Levels);
        x_ = x;
        y_ = y;
        lives_ = lives;
    } else if (id == "astdelux") {
        const auto& a = static_cast<const AsteroidsDeluxe&>(b);
        const auto e = ast_.update(a);
        ev.death = e.death;
        if (e.extra_life) add(Metric::Extra);
        // Bit 7 of an object's status: it blows up.
        for (int i = 0; i < int(status_.size()); ++i) {
            const uint8_t s = a.peek(uint16_t(AsteroidsDeluxe::kStatus + i));
            uint8_t& last = status_[size_t(i)];
            if (valid_ && (s & 0x80) && last && !(last & 0x80)) {
                if (i == AsteroidsDeluxe::kSaucer) add(Metric::Special);
                else if (i != AsteroidsDeluxe::kShip) add(Metric::Kills);
            }
            last = s;
        }
    } else if (id == "llander") {
        const auto& l = static_cast<const LunarLander&>(b);
        const auto e = lander_.update(l);
        const int score = l.score(0);
        const bool flying = (l.peek(LunarLander::kPhase) & 0xC0) == 0x40;
        // The points tell what happened: 5 for a crash, 15 times the site's
        // multiplier for a hard landing, 50 times for a perfect one. They
        // come on the frame the flight ends, or one frame before or after:
        // compared with the score as the flight began.
        if (flying && !flying_) landing_base_ = score;
        if (e.any()) landing_wait_ = 82;
        if (flying) landing_wait_ = 0;
        if (landing_wait_ > 0) {
            --landing_wait_;
            const int points = score - landing_base_;
            if (e.crash || (points > 0 && points < 15)) {
                ev.death = true;
                landing_wait_ = 0;
            } else if (points >= 15) {
                add(Metric::Levels);
                if (points % 50 == 0) add(Metric::Special);
                landing_wait_ = 0;
            }
        }
        flying_ = flying;
    }
    return ev;
}

std::vector<const Achievement*> PlayTracker::update(const Board& b, bool counts, const std::string& day,
                                                    GameRecord& rec) {
    std::vector<const Achievement*> reached;
    const bool running = b.game_running();
    const int players = b.players();
    if (running && !running_) { // a new game
        reset();
        resync(b);
        for (int p = 0; p < 2; ++p) old_score_[size_t(p)] = b.score(p);
        settle_ = kSettle;
        ++rec.games;
    }
    if (!running && running_ && counts) { // the end of a game
        for (int p = 0; p < 2; ++p) {
            const int64_t s = run_[size_t(p)][size_t(Metric::Score)];
            if (s <= 0) continue;
            rec.total[size_t(Metric::Score)] += s;
            ++rec.runs;
        }
    }
    running_ = running;
    if (!running) {
        valid_ = false;
        return reached;
    }
    rec.seconds += 1.0 / b.info().refresh_hz;

    const int player = std::clamp(b.current_player(), 0, 1);
    if (player != player_) { // the other player's turn: the game swaps their counters
        resync(b);
        settle_ = kSettle;
    }
    player_ = player;
    const Events ev = watch(b);
    valid_ = true;
    if (settle_ > 0) --settle_;
    if (!counts) return reached;

    const size_t p = size_t(player);
    MetricValues& run = run_[p];
    for (int m = 0; m < kMetricCount; ++m) {
        run[size_t(m)] += ev.add[size_t(m)];
        rec.total[size_t(m)] += ev.add[size_t(m)];
    }
    if (ev.death) {
        ++run[size_t(Metric::Deaths)];
        ++rec.total[size_t(Metric::Deaths)];
        streak_[p] = alive_[p] = 0;
    }
    streak_[p] += ev.add[size_t(Metric::Levels)];
    ++alive_[p];
    auto raise = [](int64_t& v, int64_t to) { v = std::max(v, to); };
    raise(run[size_t(Metric::Flawless)], streak_[p]);
    raise(run[size_t(Metric::Survive)], int64_t(double(alive_[p]) / b.info().refresh_hz));
    if (player < players) {
        const int now = b.score(player);
        if (now < old_score_[p]) old_score_[p] = 0;
        if (old_score_[p] == 0) run[size_t(Metric::Score)] = now;
    }
    for (int m = 0; m < kMetricCount; ++m)
        if (m != int(Metric::Score)) raise(rec.top[size_t(m)], run[size_t(m)]);
    raise(rec.best, run[size_t(Metric::Score)]);

    for (const Achievement& a : achievements()) {
        if (std::string_view(a.game) != b.info().id || rec.unlocked(a)) continue;
        const int64_t v = a.total ? rec.total[size_t(a.metric)] : run[size_t(a.metric)];
        if (v < a.target) continue;
        rec.done[a.id] = day;
        reached.push_back(&a);
    }
    return reached;
}

// The run in a saved state: "RUN1", the count of metrics, then for each
// player the metrics, the series and the time, 32 bits little endian.
std::vector<uint8_t> PlayTracker::save() const {
    std::vector<uint8_t> out = {'R', 'U', 'N', '1', uint8_t(kMetricCount), 0, 0, 0};
    auto put = [&](int64_t v) {
        const uint32_t u = uint32_t(std::clamp<int64_t>(v, 0, 0x7FFFFFFF));
        for (int k = 0; k < 4; ++k) out.push_back(uint8_t(u >> (8 * k)));
    };
    for (size_t p = 0; p < 2; ++p) {
        for (int64_t v : run_[p]) put(v);
        put(streak_[p]);
        put(alive_[p]);
    }
    return out;
}

void PlayTracker::load(const std::vector<uint8_t>& data) {
    reset();
    constexpr size_t kSize = 8 + 2 * 4 * (size_t(kMetricCount) + 2);
    if (data.size() != kSize || data[0] != 'R' || data[1] != 'U' || data[2] != 'N' || data[3] != '1' ||
        data[4] != kMetricCount)
        return;
    size_t at = 8;
    auto get = [&] {
        uint32_t u = 0;
        for (int k = 0; k < 4; ++k) u |= uint32_t(data[at++]) << (8 * k);
        return int64_t(u & 0x7FFFFFFF);
    };
    for (size_t p = 0; p < 2; ++p) {
        for (int64_t& v : run_[p]) v = get();
        streak_[p] = get();
        alive_[p] = get();
    }
}

} // namespace ae
