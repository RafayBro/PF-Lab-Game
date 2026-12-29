#include <iostream>
#include <fstream>
#include <string>
#include <cmath>
#include <limits>
#include <iomanip>
#include <algorithm>

using namespace std;

// ==========================================
// SHARED TYPES & CONSTANTS (game_types.h)
// ==========================================
const int GRID_SIZE = 5;
const int MAX_TURNS = 12;
const int TARGET_MARKS = 80;

struct Player {
    string name;
    int row, col;
    int marks, suspicion, chits;
    int turnsUsed, lastChoice;
};

struct ScoreRecord {
    string playerName;
    int finalMarks, turnsUsed;
};

// ==========================================
// SHAHEER - UI & INPUT (module1.h)
// ==========================================
int getValidChoice(int minOpt, int maxOpt) {
    int choice;
    while (true) {
        cout << "> Choice (" << minOpt << "-" << maxOpt << "): ";
        if (cin >> choice && choice >= minOpt && choice <= maxOpt) {
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            return choice;
        }
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        cout << "  Invalid! Enter a number from " << minOpt << " to " << maxOpt << ".\n";
    }
}

void printHallGrid(char hallGrid[5][5]) {
    cout << "      0   1   2   3   4\n";
    cout << "    +---+---+---+---+---+\n";
    for (int r = 0; r < GRID_SIZE; r++) {
        cout << "  " << r << " |";
        for (int c = 0; c < GRID_SIZE; c++) {
            cout << " " << hallGrid[r][c] << " |";
        }
        if (r == 0) cout << "  <- Teacher Walkway";
        if (r == 2) cout << "  <- Aisles: Col 1 & 3";
        cout << "\n    +---+---+---+---+---+\n";
    }
}

int showMainMenu() {
    cout << "\n=== EXAM DAY ===\n"
         << "1. Start Exam\n2. Help & Rules\n3. Best Scores\n4. Exit\n";
    return getValidChoice(1, 4);
}

void drawGameScreen(char hallGrid[5][5], Player p, int maxTurns) {
    int invigRow = 0, invigCol = 0;
    for (int r = 0; r < GRID_SIZE; r++)
        for (int c = 0; c < GRID_SIZE; c++)
            if (hallGrid[r][c] == 'T') { invigRow = r; invigCol = c; }

    int filled = p.suspicion / 10;
    string bar = "[" + string(filled, '#') + string(10 - filled, '.') + "]";

    cout << "\n------------------------------------------\n"
         << "Turn " << (p.turnsUsed + 1) << "/" << maxTurns
         << " | " << p.name << " [" << p.row << "][" << p.col << "]\n"
         << "Marks: " << p.marks << "/" << TARGET_MARKS
         << " | Suspicion: " << bar << " " << p.suspicion << "/100\n"
         << "Chits: " << p.chits
         << ((p.turnsUsed < maxTurns / 2) ? " (Valid: Turns 1-6)\n" : " (EXPIRED)\n\n");

    printHallGrid(hallGrid);

    if (abs(invigRow - p.row) <= 1 && abs(invigCol - p.col) <= 1)
        cout << "\n[!] DANGER ZONE: Invigilator is next to your desk!\n";

    cout << "\n1. Write Yourself (+4 marks, -5 susp)\n"
         << "2. Peek Neighbor  (+12 marks, +20 susp)\n"
         << "3. Use Cheat Chit (+16 marks, +15 susp, -1 chit)\n";
}

void showHelp() {
    cout << "\n=== HOW TO PLAY ===\n"
         << "Goal: Reach " << TARGET_MARKS << "+ marks in " << MAX_TURNS
         << " turns with suspicion < 100.\n"
         << "Map:  P=You, D=Desks (Cols 0,2,4), T=Teacher, ' '=Aisles (Row 0, Cols 1,3).\n"
         << "Rules:\n"
         << "  1. Sight: Cheating pulls T down the aisle; writing pushes T back.\n"
         << "     Cheating within 1 cell of T adds +25 suspicion.\n"
         << "  2. Chits: Valid only in Turns 1-6 (expire after Turn 6).\n"
         << "  3. Nervousness: Cheating 2 turns in a row adds +15 suspicion.\n";
}

void showMessage(int gameStatus) {
    if (gameStatus == 1)      cout << "\nYOU ACED THE EXAM! Well played!\n";
    else if (gameStatus == 2) cout << "\nBUSTED! Suspicion hit 100—paper confiscated!\n";
    else if (gameStatus == 3) cout << "\nTIME'S UP! Failed to reach " << TARGET_MARKS << " marks.\n";
}

// ==========================================
// RAFAY - SETUP & TEACHER PATROL (module2.h)
// ==========================================
void initGame(char hallGrid[5][5], Player* p, int* invigRow, int* invigCol, int* invigDir) {
    for (int r = 0; r < GRID_SIZE; r++)
        for (int c = 0; c < GRID_SIZE; c++)
            hallGrid[r][c] = (r == 0 || c == 1 || c == 3) ? ' ' : 'D';

    *invigRow = 0;
    *invigCol = 0;
    *invigDir = 1;
    hallGrid[0][0] = 'T';

    cout << "\n=== CHOOSE YOUR SEAT ===\n";
    printHallGrid(hallGrid);

    cout << "Pick desk ROW:\n";
    p->row = getValidChoice(1, 4);

    do {
        cout << "Pick desk COL (0, 2, or 4):\n";
        p->col = getValidChoice(0, 4);
        if (p->col % 2 != 0) cout << "  Cols 1 and 3 are teacher aisles! Choose 0, 2, or 4.\n";
    } while (p->col % 2 != 0);

    hallGrid[p->row][p->col] = 'P';
    p->marks = p->suspicion = p->turnsUsed = p->lastChoice = 0;
    p->chits = 2;
}

void moveInvigilator(char hallGrid[5][5], int* invigRow, int* invigCol, int* invigDir, int choice, Player p) {
    hallGrid[*invigRow][*invigCol] = ' '; // Clear old aisle cell

    bool cheated = (choice == 2 || choice == 3);
    if (cheated) {
        int targetAisle = (p.col == 4) ? 3 : (p.col == 0 ? 1 : ((*invigCol >= 2) ? 3 : 1));
        if (*invigRow == 0 && *invigCol != targetAisle) {
            *invigCol += (*invigCol < targetAisle) ? 1 : -1;
        } else if (*invigRow < p.row) {
            (*invigRow)++;
        } else if (*invigRow > p.row) {
            (*invigRow)--;
        }
    } else {
        if (*invigRow > 0) {
            (*invigRow)--;
        } else {
            if (*invigCol == 0) *invigDir = 1;
            if (*invigCol == GRID_SIZE - 1) *invigDir = -1;
            *invigCol += *invigDir;
        }
    }

    hallGrid[*invigRow][*invigCol] = 'T';
}

// ==========================================
// ISMAIL - ACTIONS, RULES & WIN/LOSE (module3.h)
// ==========================================
void executeChoice(int choice, Player* p, int maxTurns) {
    if (choice == 1) {
        p->marks += 4;
        p->suspicion -= 5;
        cout << "  Wrote honestly: +4 marks, -5 suspicion.\n";
    } else if (choice == 2) {
        p->marks += 12;
        p->suspicion += 20;
        cout << "  Peeked at neighbor: +12 marks, +20 suspicion.\n";
    } else {
        if (p->turnsUsed >= maxTurns / 2 || p->chits <= 0) {
            p->suspicion += 10;
            cout << "  Chit unavailable/expired! +0 marks, +10 suspicion.\n";
        } else {
            p->chits--;
            p->marks += 16;
            p->suspicion += 15;
            cout << "  Used chit: +16 marks, +15 suspicion (" << p->chits << " left).\n";
        }
    }
}

void applyTurnRules(Player* p, int choice, char hallGrid[5][5], int invigRow, int invigCol) {
    bool cheated = (choice == 2 || choice == 3);

    if (cheated && abs(invigRow - p->row) <= 1 && abs(invigCol - p->col) <= 1) {
        p->suspicion += 25;
        cout << "  [Rule 1] Spotted in Danger Zone! +25 suspicion.\n";
    }
    if (cheated && (p->lastChoice == 2 || p->lastChoice == 3)) {
        p->suspicion += 15;
        cout << "  [Rule 3] Cheated two turns in a row! +15 suspicion.\n";
    }

    p->suspicion = max(0, min(100, p->suspicion));
    p->marks = min(100, p->marks);
    p->lastChoice = choice;
}

int checkWinLose(Player p, int maxTurns, int targetMarks) {
    if (p.suspicion >= 100) return 2;
    if (p.marks >= targetMarks) return 1;
    if (p.turnsUsed >= maxTurns) return 3;
    return 0;
}

// ==========================================
// FAHAD - SCORE FILES (module4.h)
// ==========================================
void saveBestScore(ScoreRecord rec) {
    ofstream fout("scores.txt", ios::app);
    if (!fout) {
        cout << "  Error: could not save score.\n";
        return;
    }
    fout << rec.playerName << " " << rec.finalMarks << " " << rec.turnsUsed << "\n";
    cout << "  Score saved!\n";
}

void showBestScores() {
    ifstream fin("scores.txt");
    ScoreRecord topScores[50];
    int count = 0;

    while (fin && count < 50 &&
           fin >> topScores[count].playerName >> topScores[count].finalMarks >> topScores[count].turnsUsed) {
        count++;
    }

    cout << "\n=== BEST SCORES ===\n";
    if (count == 0) {
        cout << "No winning scores recorded yet.\n";
        return;
    }

    for (int i = 0; i < count - 1; i++) {
        for (int j = 0; j < count - i - 1; j++) {
            bool outOfOrder = (topScores[j].finalMarks < topScores[j + 1].finalMarks) ||
                              (topScores[j].finalMarks == topScores[j + 1].finalMarks &&
                               topScores[j].turnsUsed > topScores[j + 1].turnsUsed);
            if (outOfOrder) swap(topScores[j], topScores[j + 1]);
        }
    }

    cout << left << setw(6) << "Rank" << setw(16) << "Student" << setw(8) << "Marks" << "Turns\n";
    for (int i = 0; i < count; i++) {
        cout << left << setw(6) << (i + 1)
             << setw(16) << topScores[i].playerName
             << setw(8) << topScores[i].finalMarks
             << topScores[i].turnsUsed << "\n";
    }
}

// ==========================================
// RAFAY - MAIN INTEGRATION (main.cpp)
// ==========================================
int main() {
    char hallGrid[5][5];
    Player player;
    int invigRow = 0, invigCol = 0, invigDir = 1;

    while (true) {
        int menuOpt = showMainMenu();
        if (menuOpt == 4) break;

        if (menuOpt == 1) {
            cout << "\nFirst name (no spaces): ";
            cin >> player.name;
            cin.ignore(numeric_limits<streamsize>::max(), '\n');

            initGame(hallGrid, &player, &invigRow, &invigCol, &invigDir);
            int gameStatus = 0;

            while (gameStatus == 0) {
                drawGameScreen(hallGrid, player, MAX_TURNS);
                int choice = getValidChoice(1, 3);

                cout << "\n--- Turn " << (player.turnsUsed + 1) << " ---\n";
                executeChoice(choice, &player, MAX_TURNS);
                applyTurnRules(&player, choice, hallGrid, invigRow, invigCol);
                moveInvigilator(hallGrid, &invigRow, &invigCol, &invigDir, choice, player);

                player.turnsUsed++;
                gameStatus = checkWinLose(player, MAX_TURNS, TARGET_MARKS);
            }

            cout << "\nFinal -> Marks: " << player.marks << "/" << TARGET_MARKS
                 << " | Suspicion: " << player.suspicion << "/100"
                 << " | Turns: " << player.turnsUsed << "/" << MAX_TURNS << "\n";
            showMessage(gameStatus);

            if (gameStatus == 1)
                saveBestScore({ player.name, player.marks, player.turnsUsed });
        } else if (menuOpt == 2) {
            showHelp();
        } else if (menuOpt == 3) {
            showBestScores();
        }
    }
    return 0;
}
