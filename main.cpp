#include <iostream>
#include <fstream>
#include <string>
#include <cmath>
#include <limits>
#include <iomanip>

using namespace std;

// ==========================================
// SHARED TYPES & CONSTANTS (game_types.h)
// ==========================================
const int GRID_SIZE = 5;
const int MAX_TURNS = 12;
const int TARGET_MARKS = 80;

struct Player {
    string name;
    int marks;
    int suspicion;
    int chits;
    int turnsUsed;
    int lastChoice;
};

struct ScoreRecord {
    string playerName;
    int finalMarks;
    int turnsUsed;
};

// ==========================================
// PROTOTYPES
// ==========================================
// Shaheer (module1.h)
void drawGameScreen(char hallGrid[5][5], Player p, int maxTurns);
void showHelp();
void showMessage(int gameStatus);
int getValidChoice(int minOpt, int maxOpt);
int showMainMenu();

// Rafay (module2.h)
void initGame(char hallGrid[5][5], Player* p, int* invigRow, int* invigCol, int* invigDir);
void moveInvigilator(char hallGrid[5][5], int* invigRow, int* invigCol, int* invigDir, int choice);

// Ismail (module3.h)
void executeChoice(int choice, Player* p, int maxTurns);
void applyTurnRules(Player* p, int choice, char hallGrid[5][5], int invigRow, int invigCol);
int checkWinLose(Player p, int maxTurns, int targetMarks);

// Fahad (module4.h)
void saveBestScore(ScoreRecord rec);
void showBestScores();

// ==========================================
// SHAHEER - UI & INPUT (module1.h)
// ==========================================
int getValidChoice(int minOpt, int maxOpt) {
    int choice;
    while (true) {
        cout << "> Enter choice (" << minOpt << "-" << maxOpt << "): ";
        cin >> choice;

        if (cin.fail() || choice < minOpt || choice > maxOpt) {
            cin.clear();
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            cout << "  [Invalid input] Please enter a number between "
                 << minOpt << " and " << maxOpt << ".\n";
        } else {
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            return choice;
        }
    }
}

int showMainMenu() {
    cout << "\n==================================================\n";
    cout << "                    EXAM DAY                      \n";
    cout << "==================================================\n";
    cout << "  1. Start Exam\n";
    cout << "  2. Help & Rules\n";
    cout << "  3. Best Scores\n";
    cout << "  4. Exit\n";
    cout << "--------------------------------------------------\n";
    return getValidChoice(1, 4);
}

void drawGameScreen(char hallGrid[5][5], Player p, int maxTurns) {
    // Find T on hallGrid to show danger warning
    int invigRow = 0, invigCol = 0;
    for (int r = 0; r < GRID_SIZE; r++) {
        for (int c = 0; c < GRID_SIZE; c++) {
            if (hallGrid[r][c] == 'T') {
                invigRow = r;
                invigCol = c;
            }
        }
    }

    // Build suspicion bar [####......]
    int filled = p.suspicion / 10;
    string bar = "[";
    for (int i = 0; i < 10; i++) {
        bar += (i < filled) ? '#' : '.';
    }
    bar += "]";

    cout << "\n==================================================\n";
    cout << "  EXAM DAY  |  Turn " << (p.turnsUsed + 1) << " / " << maxTurns
         << "  |  Student: " << p.name << "\n";
    cout << "==================================================\n";
    cout << "  Marks:     " << p.marks << " / " << TARGET_MARKS << " (Goal)\n";
    cout << "  Suspicion: " << bar << " " << p.suspicion << " / 100\n";
    cout << "  Chits:     " << p.chits
         << ((p.turnsUsed < maxTurns / 2) ? "  (Valid through Turn 6)" : "  (EXPIRED - Section B!)")
         << "\n";
    cout << "--------------------------------------------------\n";
    cout << "  EXAM HALL (P = You [4][2], T = Invigilator)\n\n";
    cout << "        0   1   2   3   4\n";
    cout << "      +---+---+---+---+---+\n";
    for (int r = 0; r < GRID_SIZE; r++) {
        cout << "    " << r << " |";
        for (int c = 0; c < GRID_SIZE; c++) {
            cout << " " << hallGrid[r][c] << " |";
        }
        if (r == 0) cout << "  <- Front (Board)";
        if (r == 4) cout << "  <- Back Row (You)";
        cout << "\n      +---+---+---+---+---+\n";
    }

    bool dangerZone = (invigRow == 3 && abs(invigCol - 2) <= 1) ||
                      (invigRow >= 2 && invigCol == 2);
    if (dangerZone) {
        cout << "\n  [!] DANGER ZONE: Invigilator has direct sight on you!\n";
    }

    cout << "--------------------------------------------------\n";
    cout << "  Choose your action:\n";
    cout << "    1. Write Yourself  (+4 marks,  -5 susp, pushes T back)\n";
    cout << "    2. Peek Neighbor   (+12 marks, +20 susp, pulls T closer)\n";
    cout << "    3. Use Cheat Chit  (+16 marks, +15 susp, -1 chit, pulls T closer)\n";
    cout << "--------------------------------------------------\n";
}

void showHelp() {
    cout << "\n==================================================\n";
    cout << "                   HOW TO PLAY                    \n";
    cout << "==================================================\n";
    cout << "  Goal: Reach " << TARGET_MARKS << "+ marks within " << MAX_TURNS
         << " turns without hitting 100 suspicion.\n\n";
    cout << "  Grid Symbols:\n";
    cout << "    P = Your desk (fixed in back row [4][2])\n";
    cout << "    T = Invigilator (patrols rows 0-3)\n";
    cout << "    . = Empty / other desks\n\n";
    cout << "  Rules:\n";
    cout << "    1. Invigilator Sight: T walks left/right each turn. Cheating\n";
    cout << "       pulls T 1 row closer; writing pushes T 1 row back.\n";
    cout << "       Cheating in T's Danger Zone adds +25 extra suspicion.\n";
    cout << "    2. Section-A Chits: Your 2 chits only work in Turns 1-6.\n";
    cout << "       After Turn 6, chits expire (0 marks, +10 suspicion).\n";
    cout << "    3. Nervous Evidence: Cheating (Peek/Chit) 2 turns in a row\n";
    cout << "       adds +15 extra suspicion.\n";
    cout << "==================================================\n";
}

void showMessage(int gameStatus) {
    cout << "\n==================================================\n";
    switch (gameStatus) {
        case 1:
            cout << "  YOU ACED THE EXAM! Brilliant strategy & clean escape!\n";
            break;
        case 2:
            cout << "  BUSTED! Suspicion hit 100—the invigilator took your paper!\n";
            break;
        case 3:
            cout << "  TIME'S UP! The bell rang before you reached " << TARGET_MARKS << " marks.\n";
            break;
        default:
            cout << "  Exam ended.\n";
    }
    cout << "==================================================\n";
}

// ==========================================
// RAFAY - SETUP & TEACHER PATROL (module2.h)
// ==========================================
void initGame(char hallGrid[5][5], Player* p, int* invigRow, int* invigCol, int* invigDir) {
    for (int r = 0; r < GRID_SIZE; r++) {
        for (int c = 0; c < GRID_SIZE; c++) {
            hallGrid[r][c] = '.';
        }
    }

    *invigRow = 0;
    *invigCol = 0;
    *invigDir = 1;

    hallGrid[4][2] = 'P';
    hallGrid[*invigRow][*invigCol] = 'T';

    p->marks = 0;
    p->suspicion = 0;
    p->chits = 2;
    p->turnsUsed = 0;
    p->lastChoice = 0;
}

void moveInvigilator(char hallGrid[5][5], int* invigRow, int* invigCol, int* invigDir, int choice) {
    // Clear old T position
    hallGrid[*invigRow][*invigCol] = '.';

    // Horizontal bounce across columns 0..4
    if (*invigCol == GRID_SIZE - 1) {
        *invigDir = -1;
    } else if (*invigCol == 0) {
        *invigDir = 1;
    }
    *invigCol += *invigDir;

    // Noise reaction: cheat pulls T closer (max row 3), honest write pushes T back (min row 0)
    if (choice == 2 || choice == 3) {
        if (*invigRow < 3) (*invigRow)++;
    } else {
        if (*invigRow > 0) (*invigRow)--;
    }

    hallGrid[*invigRow][*invigCol] = 'T';
}

// ==========================================
// ISMAIL - ACTIONS, RULES & WIN/LOSE (module3.h)
// ==========================================
void executeChoice(int choice, Player* p, int maxTurns) {
    switch (choice) {
        case 1: // Write Yourself
            p->marks += 4;
            p->suspicion -= 5;
            cout << "  -> Wrote honestly: +4 marks, -5 suspicion.\n";
            break;

        case 2: // Peek at Neighbor
            p->marks += 12;
            p->suspicion += 20;
            cout << "  -> Peeked at neighbor: +12 marks, +20 suspicion.\n";
            break;

        case 3: // Use Cheat Chit
            if (p->turnsUsed >= maxTurns / 2) {
                p->suspicion += 10;
                cout << "  -> [Rule 2] Chits expired after Turn 6! +0 marks, +10 suspicion.\n";
            } else if (p->chits <= 0) {
                p->suspicion += 10;
                cout << "  -> No chits left! Fumbled in pocket: +0 marks, +10 suspicion.\n";
            } else {
                p->chits--;
                p->marks += 16;
                p->suspicion += 15;
                cout << "  -> Used cheat chit: +16 marks, +15 suspicion. (" << p->chits << " left)\n";
            }
            break;
    }
}

void applyTurnRules(Player* p, int choice, char hallGrid[5][5], int invigRow, int invigCol) {
    bool isCheating = (choice == 2 || choice == 3);
    bool dangerZone = (invigRow == 3 && abs(invigCol - 2) <= 1) ||
                      (invigRow >= 2 && invigCol == 2);

    // Rule 1: Invigilator Sight
    if (isCheating && dangerZone) {
        p->suspicion += 25;
        cout << "  -> [Rule 1] Caught in Invigilator's Danger Zone! +25 extra suspicion!\n";
    }

    // Rule 3: Consecutive Cheat Penalty
    if (isCheating && (p->lastChoice == 2 || p->lastChoice == 3)) {
        p->suspicion += 15;
        cout << "  -> [Rule 3] Cheated two turns in a row (nervous)! +15 extra suspicion!\n";
    }

    // Extra instructor rule goes right here on Tuesday!

    // Clamp stats cleanly
    if (p->suspicion < 0) p->suspicion = 0;
    if (p->suspicion > 100) p->suspicion = 100;
    if (p->marks > 100) p->marks = 100;

    p->lastChoice = choice;
}

int checkWinLose(Player p, int maxTurns, int targetMarks) {
    if (p.suspicion >= 100) return 2;          // Caught
    if (p.marks >= targetMarks) return 1;      // Won
    if (p.turnsUsed >= maxTurns) return 3;     // Time Up
    return 0;                                  // Ongoing
}

// ==========================================
// FAHAD - SCORE FILES (module4.h)
// ==========================================
void saveBestScore(ScoreRecord rec) {
    ofstream fout("scores.txt", ios::app);
    if (!fout) {
        cout << "  [Error] Could not open scores.txt for saving.\n";
        return;
    }
    fout << rec.playerName << " " << rec.finalMarks << " " << rec.turnsUsed << "\n";
    fout.close();
    cout << "  Score saved to scores.txt!\n";
}

void showBestScores() {
    ifstream fin("scores.txt");
    ScoreRecord topScores[50];
    int recordCount = 0;

    if (fin) {
        while (recordCount < 50 &&
               fin >> topScores[recordCount].playerName
                   >> topScores[recordCount].finalMarks
                   >> topScores[recordCount].turnsUsed) {
            recordCount++;
        }
        fin.close();
    }

    cout << "\n==================================================\n";
    cout << "                   BEST SCORES                    \n";
    cout << "==================================================\n";

    if (recordCount == 0) {
        cout << "  No winning scores recorded yet. Ace an exam first!\n";
        cout << "==================================================\n";
        return;
    }

    // Sort descending by marks (tie-breaker: fewer turns)
    for (int i = 0; i < recordCount - 1; i++) {
        for (int j = 0; j < recordCount - i - 1; j++) {
            bool swapNeeded = false;
            if (topScores[j].finalMarks < topScores[j + 1].finalMarks) {
                swapNeeded = true;
            } else if (topScores[j].finalMarks == topScores[j + 1].finalMarks &&
                       topScores[j].turnsUsed > topScores[j + 1].turnsUsed) {
                swapNeeded = true;
            }
            if (swapNeeded) {
                ScoreRecord temp = topScores[j];
                topScores[j] = topScores[j + 1];
                topScores[j + 1] = temp;
            }
        }
    }

    cout << "  " << left << setw(6) << "Rank"
         << setw(18) << "Student"
         << setw(10) << "Marks"
         << setw(10) << "Turns" << "\n";
    cout << "  --------------------------------------------\n";
    for (int i = 0; i < recordCount; i++) {
        cout << "  " << left << setw(6) << (i + 1)
             << setw(18) << topScores[i].playerName
             << setw(10) << topScores[i].finalMarks
             << setw(10) << topScores[i].turnsUsed << "\n";
    }
    cout << "==================================================\n";
}

// ==========================================
// RAFAY - MAIN INTEGRATION (main.cpp)
// ==========================================
int main() {
    char hallGrid[5][5];
    Player player;
    int invigRow = 0, invigCol = 0, invigDir = 1;
    int choice = 0, gameStatus = 0, menuOpt = 0;
    ScoreRecord rec;

    while (true) {
        menuOpt = showMainMenu();

        if (menuOpt == 1) {
            cout << "\nEnter your first name (no spaces): ";
            cin >> player.name;
            cin.ignore(numeric_limits<streamsize>::max(), '\n');

            initGame(hallGrid, &player, &invigRow, &invigCol, &invigDir);
            gameStatus = 0;

            while (gameStatus == 0) {
                drawGameScreen(hallGrid, player, MAX_TURNS);
                choice = getValidChoice(1, 3);

                cout << "\n--- Turn " << (player.turnsUsed + 1) << " Result ---\n";
                executeChoice(choice, &player, MAX_TURNS);
                applyTurnRules(&player, choice, hallGrid, invigRow, invigCol);
                moveInvigilator(hallGrid, &invigRow, &invigCol, &invigDir, choice);

                player.turnsUsed++;
                gameStatus = checkWinLose(player, MAX_TURNS, TARGET_MARKS);
            }

            cout << "\nFinal Stats -> Marks: " << player.marks << "/" << TARGET_MARKS
                 << " | Suspicion: " << player.suspicion << "/100"
                 << " | Turns Used: " << player.turnsUsed << "/" << MAX_TURNS << "\n";
            showMessage(gameStatus);

            if (gameStatus == 1) {
                rec.playerName = player.name;
                rec.finalMarks = player.marks;
                rec.turnsUsed = player.turnsUsed;
                saveBestScore(rec);
            }
        } else if (menuOpt == 2) {
            showHelp();
        } else if (menuOpt == 3) {
            showBestScores();
        } else if (menuOpt == 4) {
            cout << "\nExiting Exam Day. Good luck!\n";
            break;
        }
    }

    return 0;
}
