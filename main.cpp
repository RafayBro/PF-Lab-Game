#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>

#ifdef _WIN32
#define NOMINMAX
#include <conio.h>
#include <windows.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#else
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#endif

using namespace std;

// ==========================================
// SHARED TYPES & CONSTANTS (game_types.h)
// ==========================================
const int GRID_SIZE = 5;
const int MAX_TURNS = 12;
const int PASS_MARKS = 60;
const int ACE_MARKS = 80;
const int NUM_TEACHERS = 2;
const int BOX_INNER = 64;

// Tunable balance & QTE timers
const int START_CHITS = 2;
const double WRITE_TIME_LIMIT = 9.0;
const int WRITE_FAST_MARKS = 8;
const int WRITE_WRONG_MARKS = -1;
const int WRITE_SUSP = -10;

const double PEEK_GLANCE_TIME = 1.8;
const double PEEK_RECALL_TIME = 6.5;
const int PEEK_FULL_MARKS = 12;
const int PEEK_PART_MARKS = 6;
const int PEEK_SUSP = 20;

const double CHIT_TIME_LIMIT = 5.5;
const int CHIT_FULL_MARKS = 16;
const int CHIT_PART_MARKS = 8;
const int CHIT_GOOD_SUSP = 15;
const int CHIT_RUSTLE_SUSP = 20;
const int CHIT_LOUD_SUSP = 25;
const int BAD_CHIT_SUSP = 10;

const int SIGHT_PENALTY = 25;
const int REPEAT_PENALTY = 15;

// ANSI Colors
const string RESET = "\033[0m";
const string BOLD = "\033[1m";
const string DIM = "\033[90m";
const string RED = "\033[91m";
const string GREEN = "\033[92m";
const string YELLOW = "\033[93m";
const string CYAN = "\033[96m";
const string WHITE = "\033[97m";

struct Player {
  string name;
  int row, col;
  int marks, suspicion, chits;
  int turnsUsed, lastChoice;
};

struct Teacher {
  int row, col;
  int dir; // +1 = down (↓), -1 = up (↑)
  int minRow, maxRow;
};

struct ScoreRecord {
  string playerName;
  int finalMarks, turnsUsed;
};

// ==========================================
// CROSS-PLATFORM NON-BLOCKING INPUT HELPERS
// ==========================================
struct RawInputGuard {
#ifndef _WIN32
  struct termios oldt;
  RawInputGuard() {
    tcgetattr(STDIN_FILENO, &oldt);
    struct termios newt = oldt;
    newt.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
  }
  ~RawInputGuard() { tcsetattr(STDIN_FILENO, TCSANOW, &oldt); }
#endif
};

void sleepMs(int ms) {
#ifdef _WIN32
  Sleep(ms);
#else
  usleep(ms * 1000);
#endif
}

int pollNormalizedKey() {
#ifdef _WIN32
  if (!_kbhit())
    return -1;
  int ch = _getch();
  if (ch == 0 || ch == 224) {
    if (_kbhit())
      _getch(); // Discard arrow/function key second byte
    return -1;
  }
  if (ch == '\r' || ch == '\n')
    return '\n';
  if (ch == 8 || ch == 127)
    return '\b';
  if (ch >= 32 && ch <= 126)
    return ch;
  return -1;
#else
  timeval tv = {0, 0};
  fd_set fds;
  FD_ZERO(&fds);
  FD_SET(STDIN_FILENO, &fds);
  if (select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) <= 0)
    return -1;

  unsigned char ch = 0;
  if (read(STDIN_FILENO, &ch, 1) <= 0)
    return -1;
  if (ch == '\033') {
    // Drain multi-byte escape sequence (arrow keys, etc.) cleanly
    timeval escTv = {0, 5000};
    while (true) {
      fd_set efds;
      FD_ZERO(&efds);
      FD_SET(STDIN_FILENO, &efds);
      if (select(STDIN_FILENO + 1, &efds, nullptr, nullptr, &escTv) <= 0)
        break;
      unsigned char dump = 0;
      if (read(STDIN_FILENO, &dump, 1) <= 0)
        break;
      escTv = {0, 0};
    }
    return -1;
  }
  if (ch == '\r' || ch == '\n')
    return '\n';
  if (ch == 8 || ch == 127)
    return '\b';
  if (ch >= 32 && ch <= 126)
    return ch;
  return -1;
#endif
}

void drainKeys() {
  while (pollNormalizedKey() != -1) {
  }
}

// ==========================================
// UI HELPERS (module1.h)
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

int visibleLength(const string &s) {
  int len = 0;
  bool inEscape = false;
  for (size_t i = 0; i < s.size(); i++) {
    unsigned char ch = static_cast<unsigned char>(s[i]);
    if (ch == '\033') {
      inEscape = true;
    } else if (inEscape) {
      if (ch == 'm')
        inEscape = false;
    } else if ((ch & 0xC0) != 0x80) {
      len++;
    }
  }
  return len;
}

void boxDivider(const string &pad, const string &leftCh,
                const string &rightCh) {
  string line = leftCh;
  for (int i = 0; i < BOX_INNER; i++)
    line += "─";
  line += rightCh;
  cout << pad << CYAN << line << RESET << "\n";
}

void boxLine(const string &pad, const string &content) {
  int spaces = max(0, BOX_INNER - visibleLength(content));
  cout << pad << CYAN << "│" << RESET << content << string(spaces, ' ') << CYAN
       << "│" << RESET << "\n";
}

string makeBar(int current, int maximum, const string &color) {
  int filled = max(0, min(10, (current * 10) / maximum));
  string bar = color;
  for (int i = 0; i < filled; i++)
    bar += "█";
  bar += DIM;
  for (int i = filled; i < 10; i++)
    bar += "░";
  bar += RESET;
  return bar;
}

string makeTimerBar(double remaining, double total) {
  int filled =
      max(0, min(10, static_cast<int>((remaining / total) * 10.0 + 0.5)));
  string color = (remaining <= total * 0.3)
                     ? RED
                     : ((remaining <= total * 0.6) ? YELLOW : GREEN);
  string bar = color;
  for (int i = 0; i < filled; i++)
    bar += "█";
  bar += DIM;
  for (int i = filled; i < 10; i++)
    bar += "░";
  bar += RESET;
  return bar;
}

bool isTeacherWatching(Teacher teachers[NUM_TEACHERS], Player p) {
  for (int i = 0; i < NUM_TEACHERS; i++) {
    if (abs(teachers[i].col - p.col) > 1)
      continue;
    if (teachers[i].row == p.row)
      return true;
    if (teachers[i].row + teachers[i].dir == p.row)
      return true;
  }
  return false;
}

int getValidChoice(int minOpt, int maxOpt) {
  string pad = getLeftPad();
  int choice;
  while (true) {
    cout << pad << CYAN << "> Choice (" << minOpt << "-" << maxOpt
         << "): " << RESET;
    if (cin >> choice && choice >= minOpt && choice <= maxOpt) {
      cin.ignore(numeric_limits<streamsize>::max(), '\n');
      return choice;
    }
    cin.clear();
    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    cout << pad << RED << "  Invalid! Enter a number from " << minOpt << " to "
         << maxOpt << "." << RESET << "\n";
  }
}

void printHallGrid(char hallGrid[5][5], Teacher teachers[NUM_TEACHERS],
                   const string &pad) {
  boxLine(pad, DIM + "           0     1     2     3     4" + RESET);
  boxLine(pad, DIM + "        ┌─────┬─────┬─────┬─────┬─────┐" + RESET);

  for (int r = 0; r < GRID_SIZE; r++) {
    string rowStr = DIM + "     " + to_string(r) + "  │" + RESET;
    for (int c = 0; c < GRID_SIZE; c++) {
      char cell = hallGrid[r][c];
      if (cell == 'T') {
        string arrow = "↓";
        for (int i = 0; i < NUM_TEACHERS; i++) {
          if (teachers[i].row == r && teachers[i].col == c)
            arrow = (teachers[i].dir == 1) ? "↓" : "↑";
        }
        rowStr +=
            " " + BOLD + RED + "T" + arrow + RESET + "  " + DIM + "│" + RESET;
      } else if (cell == 'P') {
        rowStr += "  " + BOLD + GREEN + "P" + RESET + "  " + DIM + "│" + RESET;
      } else if (cell == 'D') {
        rowStr += "  " + DIM + "D" + RESET + "  " + DIM + "│" + RESET;
      } else {
        rowStr += "     " + DIM + "│" + RESET;
      }
    }
    if (r == 0)
      rowStr += DIM + "  Front of Hall" + RESET;
    if (r == 2)
      rowStr += DIM + "  Aisles: 1 & 3" + RESET;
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
  boxLine(pad, string(21, ' ') + BOLD + WHITE + "EXAM DAY - MAIN MENU" + RESET);
  boxDivider(pad, "├", "┤");
  boxLine(pad, GREEN + "  1. Start Exam" + RESET);
  boxLine(pad, CYAN + "  2. Help & Rules" + RESET);
  boxLine(pad, YELLOW + "  3. Best Scores" + RESET);
  boxLine(pad, DIM + "  4. Exit" + RESET);
  boxDivider(pad, "╰", "╯");
  return getValidChoice(1, 4);
}

void drawGameScreen(char hallGrid[5][5], Player p,
                    Teacher teachers[NUM_TEACHERS], int maxTurns) {
  string pad = getLeftPad();

  string suspColor = GREEN;
  if (p.suspicion >= 75)
    suspColor = RED;
  else if (p.suspicion >= 40)
    suspColor = YELLOW;

  string chitTag = (p.turnsUsed < maxTurns / 2)
                       ? (CYAN + " (Valid: Turns 1-6)" + RESET)
                       : (RED + " (EXPIRED)" + RESET);

  cout << "\033[2J\033[H";
  boxDivider(pad, "╭", "╮");
  boxLine(pad, BOLD + WHITE + "  EXAM DAY" + RESET + "  |  " + YELLOW +
                   "Turn " + to_string(p.turnsUsed + 1) + "/" +
                   to_string(maxTurns) + RESET + "  |  " + p.name + " [" +
                   to_string(p.row) + "][" + to_string(p.col) + "]");
  boxDivider(pad, "├", "┤");

  boxLine(pad, "  Marks:     " + makeBar(p.marks, ACE_MARKS, GREEN) + " " +
                   BOLD + GREEN + to_string(p.marks) + RESET + DIM + " (Pass " +
                   to_string(PASS_MARKS) + " / Ace " + to_string(ACE_MARKS) +
                   ")" + RESET);

  boxLine(pad, "  Suspicion: " + makeBar(p.suspicion, 100, suspColor) + " " +
                   BOLD + suspColor + to_string(p.suspicion) + "/100" + RESET);

  boxLine(pad, "  Chits:     " + to_string(p.chits) + chitTag);

  boxDivider(pad, "├", "┤");
  printHallGrid(hallGrid, teachers, pad);

  boxDivider(pad, "├", "┤");
  if (isTeacherWatching(teachers, p)) {
    boxLine(pad,
            BOLD + RED +
                "  [!] WATCHED: A teacher is beside you or facing your row!" +
                RESET);
  } else {
    boxLine(pad,
            GREEN +
                "  [OK] CLEAR: Teachers are far away or have backs turned!" +
                RESET);
  }

  boxDivider(pad, "├", "┤");
  boxLine(pad,
          GREEN +
              "  1. Write Yourself (9s Math/CS QTE: +8 / +0 / -1, -10 susp)" +
              RESET);
  boxLine(pad,
          YELLOW +
              "  2. Peek Neighbor  (Memory Glance QTE: +12 / +6, +20 susp)" +
              RESET);
  boxLine(pad, RED +
                   "  3. Use Cheat Chit (Stealth Bar QTE: +16 / +8, -1 chit)" +
                   RESET);
  boxDivider(pad, "╰", "╯");
}

void showHelp() {
  string pad = getLeftPad();
  cout << "\033[2J\033[H";
  boxDivider(pad, "╭", "╮");
  boxLine(pad, BOLD + WHITE + "  HOW TO PLAY" + RESET);
  boxDivider(pad, "├", "┤");
  boxLine(pad, "  Win Tiers: Pass at " + to_string(PASS_MARKS) +
                   "+ marks | Ace at " + to_string(ACE_MARKS) +
                   "+ marks (susp < 100).");
  boxLine(pad,
          "  Mini-Games (Every action is skill-based with auto-timeout!):");
  boxLine(pad,
          "    1. Write: Solve a 9s puzzle (+8 win, +0 timeout, -1 wrong).");
  boxLine(pad,
          "    2. Peek:  Memorize 5 letters in 1.8s, type in 6.5s (+12/+6).");
  boxLine(pad,
          "    3. Chit:  Stop the marker in the green zone in 5.5s (+16/+8).");
  boxLine(pad, "  Rules:");
  boxLine(pad, "    - Sight: Cheating while WATCHED adds +" +
                   to_string(SIGHT_PENALTY) + " suspicion.");
  boxLine(pad, "    - Chits: Valid only in Turns 1-6 (expire after Turn 6).");
  boxLine(pad, "    - Nervousness: Cheating 2 turns in a row adds +" +
                   to_string(REPEAT_PENALTY) + " suspicion.");
  boxDivider(pad, "╰", "╯");
}

void showMessage(int gameStatus) {
  string pad = getLeftPad();
  cout << "\n";
  boxDivider(pad, "╭", "╮");
  if (gameStatus == 1)
    boxLine(pad,
            BOLD + GREEN + "  YOU ACED THE EXAM (A+)! Brilliant run!" + RESET);
  else if (gameStatus == 4)
    boxLine(pad, BOLD + CYAN + "  YOU PASSED THE EXAM! Safe & steady finish!" +
                     RESET);
  else if (gameStatus == 2)
    boxLine(pad, BOLD + RED +
                     "  BUSTED! Suspicion hit 100 - paper confiscated!" +
                     RESET);
  else if (gameStatus == 3)
    boxLine(pad, BOLD + YELLOW + "  FAILED! Time ran out before reaching " +
                     to_string(PASS_MARKS) + " marks." + RESET);
  boxDivider(pad, "╰", "╯");
}

// ==========================================
// SETUP & DIRECTIONAL PATROL (module2.h)
// ==========================================
void initGame(char hallGrid[5][5], Player *p, Teacher teachers[NUM_TEACHERS]) {
  for (int r = 0; r < GRID_SIZE; r++) {
    for (int c = 0; c < GRID_SIZE; c++) {
      hallGrid[r][c] = (c == 1 || c == 3) ? ' ' : 'D';
    }
  }

  teachers[0] = {0, 1, 1, 0, 4};
  teachers[1] = {4, 3, -1, 0, 4};

  for (int i = 0; i < NUM_TEACHERS; i++) {
    hallGrid[teachers[i].row][teachers[i].col] = 'T';
  }

  string pad = getLeftPad();
  cout << "\033[2J\033[H";
  boxDivider(pad, "╭", "╮");
  boxLine(pad, BOLD + WHITE + "  CHOOSE YOUR EXAM SEAT" + RESET);
  boxDivider(pad, "├", "┤");
  printHallGrid(hallGrid, teachers, pad);
  boxDivider(pad, "╰", "╯");

  cout << pad << "Pick desk ROW (0-4):\n";
  p->row = getValidChoice(0, 4);

  while (true) {
    cout << pad << "Pick desk COL (0, 2, or 4):\n";
    p->col = getValidChoice(0, 4);
    if (p->col == 0 || p->col == 2 || p->col == 4)
      break;
    cout << pad << RED
         << "  Cols 1 and 3 are teacher aisles! Choose 0, 2, or 4.\n"
         << RESET;
  }

  hallGrid[p->row][p->col] = 'P';
  p->marks = 0;
  p->suspicion = 0;
  p->chits = START_CHITS;
  p->turnsUsed = 0;
  p->lastChoice = 0;
}

void moveInvigilators(char hallGrid[5][5], Teacher teachers[NUM_TEACHERS]) {
  for (int i = 0; i < NUM_TEACHERS; i++) {
    hallGrid[teachers[i].row][teachers[i].col] = ' ';
    teachers[i].row += teachers[i].dir;

    if (teachers[i].row >= teachers[i].maxRow)
      teachers[i].dir = -1;
    if (teachers[i].row <= teachers[i].minRow)
      teachers[i].dir = 1;

    hallGrid[teachers[i].row][teachers[i].col] = 'T';
  }
}

// ==========================================
// ACTIONS, QTE MINI-GAMES & RULES (module3.h)
// ==========================================
void executeChoice(int choice, Player* p, int maxTurns) {
    string pad = getLeftPad();
    cout << fixed << setprecision(1);

    if (choice == 1) {
        // MINI-GAME 1: Fair 9.0s Timed CS & Light Math QTE (Auto-Cutoff)
        int qType = rand() % 7; // 0-1: Light Math, 2-6: CS / C++ PF Questions
        string prompt;
        int correctAns = 0;

        if (qType == 0) {
            int a = 15 + rand() % 45; // 15..59
            int b = 11 + rand() % 25; // 11..35
            if (rand() % 2 == 0) {
                correctAns = a + b;
                prompt = "Quick Math:  " + to_string(a) + " + " + to_string(b) + " = ?";
            } else {
                if (a < b) swap(a, b);
                correctAns = a - b;
                prompt = "Quick Math:  " + to_string(a) + " - " + to_string(b) + " = ?";
            }
        } else if (qType == 1) {
            int a = 4 + rand() % 9; // 4..12
            int b = 3 + rand() % 7; // 3..9
            correctAns = a * b;
            prompt = "Quick Math:  " + to_string(a) + " * " + to_string(b) + " = ?";
        } else if (qType == 2) {
            int b = 2 + rand() % 4;        // 2..5
            int q = 2 + rand() % 7;        // 2..8
            int rem = 1 + rand() % (b - 1);
            int a = q * b + rem;
            correctAns = q;
            prompt = "C++ int:  int x = " + to_string(a) + " / " + to_string(b) + ";  x = ?";
        } else if (qType == 3) {
            int arr[4];
            for (int i = 0; i < 4; i++) arr[i] = 1 + rand() % 9;
            int idx = rand() % 4;
            correctAns = arr[idx];
            prompt = "Array:  int a[4] = {" + to_string(arr[0]) + ", " + to_string(arr[1])
                   + ", " + to_string(arr[2]) + ", " + to_string(arr[3]) + "};  a["
                   + to_string(idx) + "] = ?";
        } else if (qType == 4) {
            int start = rand() % 3;
            int limit = start + 3 + (rand() % 5);
            bool inclusive = (rand() % 2 == 0);
            correctAns = inclusive ? (limit - start + 1) : (limit - start);
            prompt = "Loop runs?  for (int i = " + to_string(start) + "; i "
                   + (inclusive ? "<= " : "< ") + to_string(limit) + "; i++)";
        } else if (qType == 5) {
            int val = 5 + rand() % 11; // 5..15 (4-bit values)
            if (val == 8) val = 11;    // Skip trivial 1000
            correctAns = val;
            string bin;
            for (int bit = 3; bit >= 0; bit--) {
                bin += ((val >> bit) & 1) ? '1' : '0';
            }
            prompt = "4-bit Binary to Decimal:  " + bin + " = ?";
        } else {
            int x = 3 + rand() % 7;
            int k = 4 + rand() % 4;
            if (rand() % 2 == 0) {
                int add = 2 + rand() % 5;
                correctAns = x + add - 1;
                prompt = "Trace:  int x = " + to_string(x) + "; x += " + to_string(add) + "; x--;  x = ?";
            } else {
                correctAns = (x > k) ? (x * 2) : (x + 3);
                prompt = "Trace:  int x = " + to_string(x) + "; if (x > " + to_string(k)
                       + ") x *= 2; else x += 3;  x = ?";
            }
        }

        cout << "\n";
        boxDivider(pad, "╭", "╮");
        boxLine(pad, BOLD + CYAN + "  EXAM QUESTION (Auto-closes at 9.0s!)" + RESET);
        boxDivider(pad, "├", "┤");
        boxLine(pad, BOLD + WHITE + "  " + prompt + RESET);
        boxDivider(pad, "╰", "╯");

        string typed;
        bool timedOut = false;

        {
            RawInputGuard rawGuard;
            drainKeys();
            chrono::steady_clock::time_point start = chrono::steady_clock::now();

            while (true) {
                double elapsed   = chrono::duration<double>(chrono::steady_clock::now() - start).count();
                double remaining = WRITE_TIME_LIMIT - elapsed;

                if (remaining <= 0.0) {
                    timedOut = true;
                    cout << "\r" << pad << RED << "  [TIME'S UP!] 0.0s remaining — prompt closed!"
                         << RESET << "\033[K\n";
                    break;
                }

                cout << "\r" << pad << "  " << makeTimerBar(remaining, WRITE_TIME_LIMIT)
                     << " " << YELLOW << remaining << "s" << RESET
                     << CYAN << " | Answer: " << WHITE << typed << "_" << RESET << "\033[K" << flush;

                int k = pollNormalizedKey();
                if (k == '\n') {
                    cout << "\n";
                    break;
                } else if (k == '\b' && !typed.empty()) {
                    typed.pop_back();
                } else if ((isdigit(k) || (k == '-' && typed.empty())) && typed.size() < 8) {
                    typed += static_cast<char>(k);
                }

                sleepMs(25);
            }
        }

        if (timedOut) {
            cout << pad << YELLOW << "  Ran out of time! +0 marks, " << WRITE_SUSP << " suspicion.\n" << RESET;
        } else {
            stringstream ss(typed);
            int userAns = 0;
            bool validInt = !typed.empty() && (ss >> userAns) && (ss >> ws).eof();
            if (validInt && userAns == correctAns) {
                p->marks += WRITE_FAST_MARKS;
                cout << pad << GREEN << "  CORRECT! +" << WRITE_FAST_MARKS
                     << " marks, " << WRITE_SUSP << " suspicion.\n" << RESET;
            } else {
                p->marks += WRITE_WRONG_MARKS;
                cout << pad << RED << "  WRONG! (Correct: " << correctAns << "). "
                     << WRITE_WRONG_MARKS << " marks, " << WRITE_SUSP << " suspicion.\n" << RESET;
            }
        }
        p->suspicion += WRITE_SUSP;

    } else if (choice == 2) {
        // MINI-GAME 2: Peek at Neighbor (1.8s Glance + 6.5s Memory Recall)
        string targetKey;
        string displayKey;
        for (int i = 0; i < 5; i++) {
            char letter = static_cast<char>('A' + (rand() % 4));
            targetKey += letter;
            displayKey += letter;
            if (i < 4) displayKey += ' ';
        }

        cout << "\n";
        boxDivider(pad, "╭", "╮");
        boxLine(pad, BOLD + YELLOW + "  PEEK AT NEIGHBOR (Memorize in 1.8s, type in 6.5s!)" + RESET);
        boxDivider(pad, "╰", "╯");

        string typed;
        bool timedOut = false;

        {
            RawInputGuard rawGuard;
            drainKeys();

            // Phase 1: Flash Neighbor's Paper
            cout << "\033[?25l" << flush;
            chrono::steady_clock::time_point glanceStart = chrono::steady_clock::now();
            while (true) {
                double elapsed = chrono::duration<double>(chrono::steady_clock::now() - glanceStart).count();
                double rem     = PEEK_GLANCE_TIME - elapsed;
                if (rem <= 0.0) break;

                cout << "\r" << pad << "  " << makeTimerBar(rem, PEEK_GLANCE_TIME)
                     << "  Neighbor: [ " << BOLD << WHITE << displayKey << RESET << " ]" << "\033[K" << flush;
                sleepMs(30);
            }
            cout << "\r" << pad << DIM << "  [You looked back to your own paper!]" << RESET << "\033[K\n";
            cout << "\033[?25h" << flush;

            // Phase 2: Recall Input with Auto-Cutoff
            drainKeys();
            chrono::steady_clock::time_point recallStart = chrono::steady_clock::now();
            while (true) {
                double elapsed = chrono::duration<double>(chrono::steady_clock::now() - recallStart).count();
                double rem     = PEEK_RECALL_TIME - elapsed;
                if (rem <= 0.0) {
                    timedOut = true;
                    cout << "\r" << pad << RED << "  [TIME'S UP!] 0.0s remaining — recall closed!"
                         << RESET << "\033[K\n";
                    break;
                }

                cout << "\r" << pad << "  " << makeTimerBar(rem, PEEK_RECALL_TIME)
                     << " " << YELLOW << rem << "s" << RESET
                     << CYAN << " | Type 5 letters: " << WHITE << typed << "_" << RESET << "\033[K" << flush;

                int k = pollNormalizedKey();
                if (k == '\n') {
                    cout << "\n";
                    break;
                } else if (k == '\b' && !typed.empty()) {
                    typed.pop_back();
                } else if (isalpha(k) && typed.size() < 5) {
                    typed += static_cast<char>(toupper(static_cast<unsigned char>(k)));
                }

                sleepMs(25);
            }
        }

        int matches = 0;
        for (size_t i = 0; i < min(targetKey.size(), typed.size()); i++) {
            if (typed[i] == targetKey[i]) matches++;
        }

        if (timedOut && typed.empty()) {
            cout << pad << RED << "  Too slow! Couldn't copy anything (" << targetKey
                 << "). +0 marks, +" << PEEK_SUSP << " suspicion.\n" << RESET;
        } else if (matches == 5) {
            p->marks += PEEK_FULL_MARKS;
            cout << pad << GREEN << "  PERFECT COPY (5/5: " << targetKey << ")! +"
                 << PEEK_FULL_MARKS << " marks, +" << PEEK_SUSP << " suspicion.\n" << RESET;
        } else if (matches >= 3) {
            p->marks += PEEK_PART_MARKS;
            cout << pad << YELLOW << "  PARTIAL PEEK (" << matches << "/5 of " << targetKey << ")! +"
                 << PEEK_PART_MARKS << " marks, +" << PEEK_SUSP << " suspicion.\n" << RESET;
        } else {
            cout << pad << RED << "  MISSED IT (" << matches << "/5 of " << targetKey << ")! +0 marks, +"
                 << PEEK_SUSP << " suspicion.\n" << RESET;
        }
        p->suspicion += PEEK_SUSP;

    } else if (choice == 3) {
        // MINI-GAME 3: Use Cheat Chit (5.5s Sweeping Stealth Bar QTE)
        bool expired = (p->turnsUsed >= maxTurns / 2);
        if (expired || p->chits <= 0) {
            p->suspicion += BAD_CHIT_SUSP;
            cout << pad << RED << "  Chit unavailable/expired! +0 marks, +"
                 << BAD_CHIT_SUSP << " suspicion.\n" << RESET;
        } else {
            p->chits--;
            cout << "\n";
            boxDivider(pad, "╭", "╮");
            boxLine(pad, BOLD + RED + "  STEALTH CHIT (Press SPACE or ENTER in the GREEN zone!)" + RESET);
            boxDivider(pad, "╰", "╯");

            const int TRACK_LEN = 21; // Quiet: 8..12, Rustle: 6..7 & 13..14, Loud: rest
            int pos = 0, dir = 1;
            bool hit = false;

            {
                RawInputGuard rawGuard;
                drainKeys();
                cout << "\033[?25l" << flush;

                chrono::steady_clock::time_point start    = chrono::steady_clock::now();
                chrono::steady_clock::time_point lastStep = start;

                while (true) {
                    chrono::steady_clock::time_point now = chrono::steady_clock::now();
                    double elapsed = chrono::duration<double>(now - start).count();
                    double rem     = CHIT_TIME_LIMIT - elapsed;

                    if (rem <= 0.0) {
                        cout << "\r" << pad << RED << "  [TIME'S UP!] Froze too long — chit dropped!"
                             << RESET << "\033[K\n";
                        break;
                    }

                    // Advance sweeping marker every 70ms
                    if (chrono::duration<double, milli>(now - lastStep).count() >= 70.0) {
                        pos += dir;
                        if (pos >= TRACK_LEN - 1) { pos = TRACK_LEN - 1; dir = -1; }
                        if (pos <= 0)             { pos = 0; dir = 1; }
                        lastStep = now;
                    }

                    string track = "[";
                    for (int i = 0; i < TRACK_LEN; i++) {
                        if (i == pos) {
                            track += BOLD + WHITE + "◆" + RESET;
                        } else if (i >= 8 && i <= 12) {
                            track += GREEN + "█" + RESET;
                        } else if ((i >= 6 && i <= 7) || (i >= 13 && i <= 14)) {
                            track += YELLOW + "▓" + RESET;
                        } else {
                            track += DIM + "░" + RESET;
                        }
                    }
                    track += "]";

                    cout << "\r" << pad << "  " << track << "  " << YELLOW << rem << "s" << RESET << "\033[K" << flush;

                    int k = pollNormalizedKey();
                    if (k == ' ' || k == '\n') {
                        hit = true;
                        cout << "\n";
                        break;
                    }

                    sleepMs(20);
                }

                cout << "\033[?25h" << flush;
            }

            if (hit && pos >= 8 && pos <= 12) {
                p->marks     += CHIT_FULL_MARKS;
                p->suspicion += CHIT_GOOD_SUSP;
                cout << pad << GREEN << "  SILENT UNFOLD! +" << CHIT_FULL_MARKS
                     << " marks, +" << CHIT_GOOD_SUSP << " suspicion (" << p->chits << " left).\n" << RESET;
            } else if (hit && ((pos >= 6 && pos <= 7) || (pos >= 13 && pos <= 14))) {
                p->marks     += CHIT_PART_MARKS;
                p->suspicion += CHIT_RUSTLE_SUSP;
                cout << pad << YELLOW << "  PAPER RUSTLED! Copied half: +" << CHIT_PART_MARKS
                     << " marks, +" << CHIT_RUSTLE_SUSP << " suspicion (" << p->chits << " left).\n" << RESET;
            } else {
                p->suspicion += CHIT_LOUD_SUSP;
                cout << pad << RED << "  LOUD FUMBLE! Chit ruined! +0 marks, +"
                     << CHIT_LOUD_SUSP << " suspicion (" << p->chits << " left).\n" << RESET;
            }
        }
    }

    p->marks     = max(0, min(100, p->marks));
    p->suspicion = max(0, min(100, p->suspicion));
}

void applyTurnRules(Player *p, int choice, Teacher teachers[NUM_TEACHERS]) {
  string pad = getLeftPad();
  bool cheated = (choice == 2 || choice == 3);
  bool wasCheating = (p->lastChoice == 2 || p->lastChoice == 3);

  if (cheated && isTeacherWatching(teachers, *p)) {
    p->suspicion += SIGHT_PENALTY;
    cout << pad << RED << "  [Rule 1] Spotted by a watching teacher! +"
         << SIGHT_PENALTY << " suspicion.\n"
         << RESET;
  }

  if (cheated && wasCheating) {
    p->suspicion += REPEAT_PENALTY;
    cout << pad << RED << "  [Rule 3] Cheated two turns in a row! +"
         << REPEAT_PENALTY << " suspicion.\n"
         << RESET;
  }

  p->suspicion = max(0, min(100, p->suspicion));
  p->lastChoice = choice;
}

int checkWinLose(Player p, int maxTurns) {
  if (p.suspicion >= 100)
    return 2;
  if (p.marks >= ACE_MARKS)
    return 1;
  if (p.turnsUsed >= maxTurns)
    return (p.marks >= PASS_MARKS) ? 4 : 3;
  return 0;
}

// ==========================================
// SCORE FILES (module4.h)
// ==========================================
void saveBestScore(ScoreRecord rec) {
  string pad = getLeftPad();
  ofstream fout("scores.txt", ios::app);
  if (!fout) {
    cout << pad << RED << "  Error: could not save score.\n" << RESET;
    return;
  }
  fout << rec.playerName << " " << rec.finalMarks << " " << rec.turnsUsed
       << "\n";
  cout << pad << GREEN << "  Score saved to scores.txt!\n" << RESET;
}

void showBestScores() {
  string pad = getLeftPad();
  ifstream fin("scores.txt");
  ScoreRecord topScores[50];
  int count = 0;

  while (count < 50 && fin >> topScores[count].playerName >>
                           topScores[count].finalMarks >>
                           topScores[count].turnsUsed) {
    count++;
  }

  cout << "\033[2J\033[H";
  boxDivider(pad, "╭", "╮");
  boxLine(pad, BOLD + WHITE + "  BEST SCORES" + RESET);
  boxDivider(pad, "├", "┤");

  if (count == 0) {
    boxLine(pad, DIM + "  No passing scores recorded yet." + RESET);
    boxDivider(pad, "╰", "╯");
    return;
  }

  for (int i = 0; i < count - 1; i++) {
    for (int j = 0; j < count - i - 1; j++) {
      bool outOfOrder =
          (topScores[j].finalMarks < topScores[j + 1].finalMarks) ||
          (topScores[j].finalMarks == topScores[j + 1].finalMarks &&
           topScores[j].turnsUsed > topScores[j + 1].turnsUsed);
      if (outOfOrder)
        swap(topScores[j], topScores[j + 1]);
    }
  }

  boxLine(pad, BOLD + "  Rank  Student         Marks   Turns   Result" + RESET);
  for (int i = 0; i < count; i++) {
    string rStr = to_string(i + 1);
    string mStr = to_string(topScores[i].finalMarks);
    string tStr = to_string(topScores[i].turnsUsed);
    string nm = topScores[i].playerName.substr(0, 14);
    string tier = (topScores[i].finalMarks >= ACE_MARKS)
                      ? (GREEN + "ACE" + RESET)
                      : (CYAN + "PASS" + RESET);
    string row = "  " + rStr + string(6 - rStr.size(), ' ') + nm +
                 string(16 - nm.size(), ' ') + mStr +
                 string(8 - mStr.size(), ' ') + tStr +
                 string(8 - tStr.size(), ' ') + tier;
    boxLine(pad, row);
  }
  boxDivider(pad, "╰", "╯");
}

// ==========================================
// MAIN INTEGRATION (main.cpp)
// ==========================================
int main() {
  srand(static_cast<unsigned int>(time(0)));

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
  Teacher teachers[NUM_TEACHERS];
  string dummy;

  while (true) {
    int menuOpt = showMainMenu();
    if (menuOpt == 4)
      break;

    string pad = getLeftPad();

    if (menuOpt == 1) {
      cout << "\n" << pad << "First name (no spaces): ";
      getline(cin, player.name);
      size_t sp = player.name.find(' ');
      if (sp != string::npos)
        player.name = player.name.substr(0, sp);
      if (player.name.empty())
        player.name = "Student";
      if (player.name.size() > 14)
        player.name = player.name.substr(0, 14);

      initGame(hallGrid, &player, teachers);
      int gameStatus = 0;

      while (gameStatus == 0) {
        drawGameScreen(hallGrid, player, teachers, MAX_TURNS);
        int choice = getValidChoice(1, 3);

        cout << "\n"
             << pad << BOLD << "--- Turn " << (player.turnsUsed + 1)
             << " Result ---\n"
             << RESET;
        executeChoice(choice, &player, MAX_TURNS);
        applyTurnRules(&player, choice, teachers);
        moveInvigilators(hallGrid, teachers);

        player.turnsUsed++;
        gameStatus = checkWinLose(player, MAX_TURNS);

        if (gameStatus == 0) {
          cout << "\n" << pad << DIM << "Press Enter for next turn..." << RESET;
          getline(cin, dummy);
        }
      }

      cout << "\n"
           << pad << "Final -> Marks: " << player.marks << "/100"
           << " | Suspicion: " << player.suspicion << "/100"
           << " | Turns: " << player.turnsUsed << "/" << MAX_TURNS << "\n";
      showMessage(gameStatus);

      if (gameStatus == 1 || gameStatus == 4)
        saveBestScore({player.name, player.marks, player.turnsUsed});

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
