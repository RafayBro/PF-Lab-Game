#include <iostream>
#include <fstream>
#include <string>
#include <cmath>
#include <limits>
#include <iomanip>
#include <algorithm>

#ifdef _WIN32
  #define NOMINMAX
  #include <windows.h>
  #ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
    #define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
  #endif
#else
  #include <sys/ioctl.h>
  #include <unistd.h>
#endif

using namespace std;

// ==========================================
// SHARED TYPES & CONSTANTS (game_types.h)
// ==========================================
const int GRID_SIZE    = 5;
const int MAX_TURNS    = 12;
const int TARGET_MARKS = 80;
const int BOX_INNER    = 62;

// Easy-to-tune game balance numbers
const int START_CHITS    = 2;
const int WRITE_MARKS    = 4;
const int WRITE_SUSP     = -5;
const int PEEK_MARKS     = 12;
const int PEEK_SUSP      = 20;
const int CHIT_MARKS     = 16;
const int CHIT_SUSP      = 15;
const int BAD_CHIT_SUSP  = 10;
const int SIGHT_PENALTY  = 25;
const int REPEAT_PENALTY = 15;

// ANSI Colors
const string RESET  = "\033[0m";
const string BOLD   = "\033[1m";
const string DIM    = "\033[90m";
const string RED    = "\033[91m";
const string GREEN  = "\033[92m";
const string YELLOW = "\033[93m";
const string CYAN   = "\033[96m";
const string WHITE  = "\033[97m";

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
string getLeftPad() {
    int termWidth = 80;
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi))
        termWidth = csbi.srWindow.Right - csbi.srWindow.Left + 1;
#else
    struct winsize w;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0 && w.ws_col > 0)
        termWidth = w.ws_col;
#endif
    return string(max(0, (termWidth - (BOX_INNER + 2)) / 2), ' ');
}

// Counts printed characters while skipping ANSI color codes & UTF-8 continuation bytes
int visibleLength(const string& s) {
    int len = 0;
    bool inEscape = false;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char ch = static_cast<unsigned char>(s[i]);
        if (ch == '\033') {
            inEscape = true;
        } else if (inEscape) {
            if (ch == 'm') inEscape = false;
        } else if ((ch & 0xC0) != 0x80) {
            len++;
        }
    }
    return len;
}

void boxDivider(const string& pad, const string& leftCh, const string& rightCh) {
    string line = leftCh;
    for (int i = 0; i < BOX_INNER; i++) line += "─";
    line += rightCh;
    cout << pad << CYAN << line << RESET << "\n";
}

void boxLine(const string& pad, const string& content) {
    int spaces = max(0, BOX_INNER - visibleLength(content));
    cout << pad << CYAN << "│" << RESET << content
         << string(spaces, ' ') << CYAN << "│" << RESET << "\n";
}

string makeBar(int current, int maximum, const string& color) {
    int filled = max(0, min(10, (current * 10) / maximum));
    string bar = color;
    for (int i = 0; i < filled; i++) bar += "█";
    bar += DIM;
    for (int i = filled; i < 10; i++) bar += "░";
    bar += RESET;
    return bar;
}

int getValidChoice(int minOpt, int maxOpt) {
    string pad = getLeftPad();
    int choice;
    while (true) {
        cout << pad << CYAN << "> Choice (" << minOpt << "-" << maxOpt << "): " << RESET;
        if (cin >> choice && choice >= minOpt && choice <= maxOpt) {
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            return choice;
        }
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        cout << pad << RED << "  Invalid! Enter a number from "
             << minOpt << " to " << maxOpt << "." << RESET << "\n";
    }
}

void printHallGrid(char hallGrid[5][5], const string& pad) {
    boxLine(pad, DIM + "           0     1     2     3     4" + RESET);
    boxLine(pad, DIM + "        ┌─────┬─────┬─────┬─────┬─────┐" + RESET);

    for (int r = 0; r < GRID_SIZE; r++) {
        string rowStr = DIM + "     " + to_string(r) + "  │" + RESET;
        for (int c = 0; c < GRID_SIZE; c++) {
            char cell = hallGrid[r][c];
            string icon = " ";
            if (cell == 'P')      icon = BOLD + GREEN + "P" + RESET;
            else if (cell == 'T') icon = BOLD + RED   + "T" + RESET;
            else if (cell == 'D') icon = DIM          + "D" + RESET;
            rowStr += "  " + icon + "  " + DIM + "│" + RESET;
        }
        if (r == 0) rowStr += DIM + "  Front Walkway" + RESET;
        if (r == 2) rowStr += DIM + "  Aisles: 1 & 3" + RESET;
        boxLine(pad, rowStr);

        if (r < GRID_SIZE - 1)
            boxLine(pad, DIM + "        ├─────┼─────┼─────┼─────┼─────┤" + RESET);
    }
    boxLine(pad, DIM + "        └─────┴─────┴─────┴─────┴─────┘" + RESET);
}

int showMainMenu() {
    string pad = getLeftPad();
    cout << "\033[2J\033[H";
    boxDivider(pad, "╭", "╮");
    boxLine(pad, string(20, ' ') + BOLD + WHITE + "EXAM DAY - MAIN MENU" + RESET);
    boxDivider(pad, "├", "┤");
    boxLine(pad, GREEN  + "  1. Start Exam" + RESET);
    boxLine(pad, CYAN   + "  2. Help & Rules" + RESET);
    boxLine(pad, YELLOW + "  3. Best Scores" + RESET);
    boxLine(pad, DIM    + "  4. Exit" + RESET);
    boxDivider(pad, "╰", "╯");
    return getValidChoice(1, 4);
}

void drawGameScreen(char hallGrid[5][5], Player p, int maxTurns) {
    string pad = getLeftPad();

    int invigRow = 0, invigCol = 0;
    for (int r = 0; r < GRID_SIZE; r++) {
        for (int c = 0; c < GRID_SIZE; c++) {
            if (hallGrid[r][c] == 'T') {
                invigRow = r;
                invigCol = c;
            }
        }
    }

    string suspColor = GREEN;
    if (p.suspicion >= 75)      suspColor = RED;
    else if (p.suspicion >= 40) suspColor = YELLOW;

    string chitTag = (p.turnsUsed < maxTurns / 2)
                         ? (CYAN + " (Valid: Turns 1-6)" + RESET)
                         : (RED  + " (EXPIRED)" + RESET);

    cout << "\033[2J\033[H";
    boxDivider(pad, "╭", "╮");
    boxLine(pad, BOLD + WHITE + "  EXAM DAY" + RESET
                 + "  |  " + YELLOW + "Turn " + to_string(p.turnsUsed + 1) + "/" + to_string(maxTurns) + RESET
                 + "  |  " + p.name + " [" + to_string(p.row) + "][" + to_string(p.col) + "]");
    boxDivider(pad, "├", "┤");

    boxLine(pad, "  Marks:     " + makeBar(p.marks, TARGET_MARKS, GREEN)
                 + " " + BOLD + GREEN + to_string(p.marks) + "/" + to_string(TARGET_MARKS) + RESET);

    boxLine(pad, "  Suspicion: " + makeBar(p.suspicion, 100, suspColor)
                 + " " + BOLD + suspColor + to_string(p.suspicion) + "/100" + RESET);

    boxLine(pad, "  Chits:     " + to_string(p.chits) + chitTag);

    boxDivider(pad, "├", "┤");
    printHallGrid(hallGrid, pad);

    if (abs(invigRow - p.row) <= 1 && abs(invigCol - p.col) <= 1) {
        boxDivider(pad, "├", "┤");
        boxLine(pad, BOLD + RED + "  [!] DANGER ZONE: Invigilator is next to your desk!" + RESET);
    }

    boxDivider(pad, "├", "┤");
    boxLine(pad, GREEN  + "  1. Write Yourself (+" + to_string(WRITE_MARKS) + " marks, " + to_string(WRITE_SUSP) + " susp)" + RESET);
    boxLine(pad, YELLOW + "  2. Peek Neighbor  (+" + to_string(PEEK_MARKS)  + " marks, +" + to_string(PEEK_SUSP) + " susp)" + RESET);
    boxLine(pad, RED    + "  3. Use Cheat Chit (+" + to_string(CHIT_MARKS)  + " marks, +" + to_string(CHIT_SUSP) + " susp, -1 chit)" + RESET);
    boxDivider(pad, "╰", "╯");
}

void showHelp() {
    string pad = getLeftPad();
    cout << "\033[2J\033[H";
    boxDivider(pad, "╭", "╮");
    boxLine(pad, BOLD + WHITE + "  HOW TO PLAY" + RESET);
    boxDivider(pad, "├", "┤");
    boxLine(pad, "  Goal: Reach " + to_string(TARGET_MARKS) + "+ marks in " + to_string(MAX_TURNS) + " turns (suspicion < 100).");
    boxLine(pad, "  Map:  P=You, D=Desks (Cols 0,2,4), T=Teacher, ' '=Aisles.");
    boxLine(pad, "  Rules:");
    boxLine(pad, "    1. Sight: Cheating pulls T down; writing pushes T back.");
    boxLine(pad, "       Cheating within 1 cell of T adds +" + to_string(SIGHT_PENALTY) + " suspicion.");
    boxLine(pad, "    2. Chits: Valid only in Turns 1-6 (expire after Turn 6).");
    boxLine(pad, "    3. Nervousness: Cheating 2 turns in a row (+15 susp).");
    boxDivider(pad, "╰", "╯");
}

void showMessage(int gameStatus) {
    string pad = getLeftPad();
    cout << "\n";
    boxDivider(pad, "╭", "╮");
    if (gameStatus == 1)
        boxLine(pad, BOLD + GREEN + "  YOU ACED THE EXAM! Well played!" + RESET);
    else if (gameStatus == 2)
        boxLine(pad, BOLD + RED + "  BUSTED! Suspicion hit 100 - paper confiscated!" + RESET);
    else if (gameStatus == 3)
        boxLine(pad, BOLD + YELLOW + "  TIME'S UP! Failed to reach " + to_string(TARGET_MARKS) + " marks." + RESET);
    boxDivider(pad, "╰", "╯");
}

// ==========================================
// RAFAY - SETUP & TEACHER PATROL (module2.h)
// ==========================================
void initGame(char hallGrid[5][5], Player* p, int* invigRow, int* invigCol, int* invigDir) {
    for (int r = 0; r < GRID_SIZE; r++) {
        for (int c = 0; c < GRID_SIZE; c++) {
            if (r == 0 || c == 1 || c == 3)
                hallGrid[r][c] = ' ';
            else
                hallGrid[r][c] = 'D';
        }
    }

    *invigRow = 0;
    *invigCol = 0;
    *invigDir = 1;
    hallGrid[0][0] = 'T';

    string pad = getLeftPad();
    cout << "\033[2J\033[H";
    boxDivider(pad, "╭", "╮");
    boxLine(pad, BOLD + WHITE + "  CHOOSE YOUR EXAM SEAT" + RESET);
    boxDivider(pad, "├", "┤");
    printHallGrid(hallGrid, pad);
    boxDivider(pad, "╰", "╯");

    cout << pad << "Pick desk ROW (1-4):\n";
    p->row = getValidChoice(1, 4);

    while (true) {
        cout << pad << "Pick desk COL (0, 2, or 4):\n";
        p->col = getValidChoice(0, 4);
        if (p->col == 0 || p->col == 2 || p->col == 4) break;
        cout << pad << RED << "  Cols 1 and 3 are teacher aisles! Choose 0, 2, or 4.\n" << RESET;
    }

    hallGrid[p->row][p->col] = 'P';
    p->marks      = 0;
    p->suspicion  = 0;
    p->chits      = START_CHITS;
    p->turnsUsed  = 0;
    p->lastChoice = 0;
}

void moveInvigilator(char hallGrid[5][5], int* invigRow, int* invigCol, int* invigDir, int choice, Player p) {
    hallGrid[*invigRow][*invigCol] = ' ';

    bool cheated = (choice == 2 || choice == 3);

    if (cheated) {
        int targetAisle = 1;
        if (p.col == 4) {
            targetAisle = 3;
        } else if (p.col == 2 && *invigCol >= 2) {
            targetAisle = 3;
        }

        if (*invigRow == 0 && *invigCol != targetAisle) {
            if (*invigCol < targetAisle) (*invigCol)++;
            else                         (*invigCol)--;
        } else if (*invigRow < p.row) {
            (*invigRow)++;
        } else if (*invigRow > p.row) {
            (*invigRow)--;
        }
    } else {
        if (*invigRow > 0) {
            (*invigRow)--;
        } else {
            if (*invigCol == 0)             *invigDir = 1;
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
    string pad = getLeftPad();

    if (choice == 1) {
        p->marks += WRITE_MARKS;
        p->suspicion += WRITE_SUSP;
        cout << pad << GREEN << "  Wrote honestly: +" << WRITE_MARKS
             << " marks, " << WRITE_SUSP << " suspicion.\n" << RESET;
    } else if (choice == 2) {
        p->marks += PEEK_MARKS;
        p->suspicion += PEEK_SUSP;
        cout << pad << YELLOW << "  Peeked at neighbor: +" << PEEK_MARKS
             << " marks, +" << PEEK_SUSP << " suspicion.\n" << RESET;
    } else if (choice == 3) {
        bool expired = (p->turnsUsed >= maxTurns / 2);
        if (expired || p->chits <= 0) {
            p->suspicion += BAD_CHIT_SUSP;
            cout << pad << RED << "  Chit unavailable/expired! +0 marks, +"
                 << BAD_CHIT_SUSP << " suspicion.\n" << RESET;
        } else {
            p->chits--;
            p->marks += CHIT_MARKS;
            p->suspicion += CHIT_SUSP;
            cout << pad << YELLOW << "  Used cheat chit: +" << CHIT_MARKS
                 << " marks, +" << CHIT_SUSP << " suspicion (" << p->chits << " left).\n" << RESET;
        }
    }

    p->suspicion = max(0, min(100, p->suspicion));
    p->marks     = min(100, p->marks);
}

void applyTurnRules(Player* p, int choice, char hallGrid[5][5], int invigRow, int invigCol) {
    string pad = getLeftPad();
    bool cheated     = (choice == 2 || choice == 3);
    bool wasCheating = (p->lastChoice == 2 || p->lastChoice == 3);
    bool nearTeacher = (abs(invigRow - p->row) <= 1 && abs(invigCol - p->col) <= 1);

    if (cheated && nearTeacher) {
        p->suspicion += SIGHT_PENALTY;
        cout << pad << RED << "  [Rule 1] Spotted in Danger Zone! +" << SIGHT_PENALTY << " suspicion.\n" << RESET;
    }

    if (cheated && wasCheating) {
        p->suspicion += REPEAT_PENALTY;
        cout << pad << RED << "  [Rule 3] Cheated two turns in a row! +" << REPEAT_PENALTY << " suspicion.\n" << RESET;
    }

    p->suspicion  = max(0, min(100, p->suspicion));
    p->lastChoice = choice;
}

int checkWinLose(Player p, int maxTurns, int targetMarks) {
    if (p.suspicion >= 100)      return 2;
    if (p.marks >= targetMarks)  return 1;
    if (p.turnsUsed >= maxTurns) return 3;
    return 0;
}

// ==========================================
// FAHAD - SCORE FILES (module4.h)
// ==========================================
void saveBestScore(ScoreRecord rec) {
    string pad = getLeftPad();
    ofstream fout("scores.txt", ios::app);
    if (!fout) {
        cout << pad << RED << "  Error: could not save score.\n" << RESET;
        return;
    }
    fout << rec.playerName << " " << rec.finalMarks << " " << rec.turnsUsed << "\n";
    cout << pad << GREEN << "  Score saved to scores.txt!\n" << RESET;
}

void showBestScores() {
    string pad = getLeftPad();
    ifstream fin("scores.txt");
    ScoreRecord topScores[50];
    int count = 0;

    while (count < 50 &&
           fin >> topScores[count].playerName >> topScores[count].finalMarks >> topScores[count].turnsUsed) {
        count++;
    }

    cout << "\033[2J\033[H";
    boxDivider(pad, "╭", "╮");
    boxLine(pad, BOLD + WHITE + "  BEST SCORES" + RESET);
    boxDivider(pad, "├", "┤");

    if (count == 0) {
        boxLine(pad, DIM + "  No winning scores recorded yet." + RESET);
        boxDivider(pad, "╰", "╯");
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

    boxLine(pad, BOLD + "  Rank  Student         Marks   Turns" + RESET);
    for (int i = 0; i < count; i++) {
        // Format cleanly with simple spacing
        string rStr = to_string(i + 1);
        string mStr = to_string(topScores[i].finalMarks);
        string tStr = to_string(topScores[i].turnsUsed);
        string nm   = topScores[i].playerName.substr(0, 14);
        string row  = "  " + rStr + string(6 - rStr.size(), ' ')
                    + nm + string(16 - nm.size(), ' ')
                    + mStr + string(8 - mStr.size(), ' ') + tStr;
        boxLine(pad, row);
    }
    boxDivider(pad, "╰", "╯");
}

// ==========================================
// RAFAY - MAIN INTEGRATION (main.cpp)
// ==========================================
int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(hOut, &mode))
        SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#endif

    cout << "\033[?1049h";

    char hallGrid[5][5];
    Player player;
    int invigRow = 0, invigCol = 0, invigDir = 1;
    string dummy;

    while (true) {
        int menuOpt = showMainMenu();
        if (menuOpt == 4) break;

        string pad = getLeftPad();

        if (menuOpt == 1) {
            cout << "\n" << pad << "First name (no spaces): ";
            getline(cin, player.name);
            size_t sp = player.name.find(' ');
            if (sp != string::npos) player.name = player.name.substr(0, sp);
            if (player.name.empty()) player.name = "Student";
            if (player.name.size() > 14) player.name = player.name.substr(0, 14);

            initGame(hallGrid, &player, &invigRow, &invigCol, &invigDir);
            int gameStatus = 0;

            while (gameStatus == 0) {
                drawGameScreen(hallGrid, player, MAX_TURNS);
                int choice = getValidChoice(1, 3);

                cout << "\n" << pad << BOLD << "--- Turn " << (player.turnsUsed + 1) << " Result ---\n" << RESET;
                executeChoice(choice, &player, MAX_TURNS);
                applyTurnRules(&player, choice, hallGrid, invigRow, invigCol);
                moveInvigilator(hallGrid, &invigRow, &invigCol, &invigDir, choice, player);

                player.turnsUsed++;
                gameStatus = checkWinLose(player, MAX_TURNS, TARGET_MARKS);

                if (gameStatus == 0) {
                    cout << "\n" << pad << DIM << "Press Enter for next turn..." << RESET;
                    getline(cin, dummy);
                }
            }

            cout << "\n" << pad << "Final -> Marks: " << player.marks << "/" << TARGET_MARKS
                 << " | Suspicion: " << player.suspicion << "/100"
                 << " | Turns: " << player.turnsUsed << "/" << MAX_TURNS << "\n";
            showMessage(gameStatus);

            if (gameStatus == 1)
                saveBestScore({ player.name, player.marks, player.turnsUsed });

            cout << "\n" << pad << DIM << "Press Enter to return to menu..." << RESET;
            getline(cin, dummy);
        } else if (menuOpt == 2) {
            showHelp();
            cout << "\n" << pad << DIM << "Press Enter to return to menu..." << RESET;
            getline(cin, dummy);
        } else if (menuOpt == 3) {
            showBestScores();
            cout << "\n" << pad << DIM << "Press Enter to return to menu..." << RESET;
            getline(cin, dummy);
        }
    }

    cout << "\033[?1049l";
    return 0;
}
