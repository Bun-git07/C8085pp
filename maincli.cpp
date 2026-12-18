#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <queue>
#include <sstream>
#include <stack>
#include <string>
#include <vector>

#ifdef _WIN32
#include <conio.h>
#include <io.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

#include "behave.hpp"
#include "class.hpp"
#include "db.hpp"
#include "quiz.hpp"
#include "user.hpp"

using namespace std;

namespace
{

const string DB_FILE = "instructions.db";
const string STORAGE_FILE = "custom_instructions.txt";
const string LEGACY_STORAGE_FILE = "instructions_backup.txt";
const string CATEGORY_NAMES[5] = {
    "Data Transfer", "Arithmetic", "Logical", "Branch", "Control"
};

string format_hex8(int val)
{
    ostringstream oss;
    oss << uppercase << hex << setw(2) << setfill('0') << (val & 0xFF) << "H";
    return oss.str();
}

string sanitize_pipe(string s)
{
    replace(s.begin(), s.end(), '|', '/');
    return trim(s);
}

void print_header(const string &title)
{
    cout << "\n==================================================================\n"
         << "  " << title << "\n"
         << "==================================================================\n";
}

void print_line()
{
    cout << "------------------------------------------------------------------\n";
}

string read_line(const string &prompt, bool *eof_hit = nullptr)
{
    cout << prompt << flush;
    string line;
    if (!getline(cin, line))
    {
        if (eof_hit)
            *eof_hit = true;
        return "";
    }
    if (eof_hit)
        *eof_hit = false;
    return line;
}

string read_password(const string &prompt)
{
    cout << prompt << flush;

#ifdef _WIN32
    if (!_isatty(_fileno(stdin)))
    {
        string line;
        getline(cin, line);
        return line;
    }

    string pw;
    while (true)
    {
        int ch = _getch();
        if (ch == '\r' || ch == '\n')
        {
            cout << "\n";
            break;
        }
        if (ch == 0 || ch == 224)
        {
            _getch();
            continue;
        }
        if (ch == '\b' || ch == 127)
        {
            if (!pw.empty())
            {
                pw.pop_back();
                cout << "\b \b" << flush;
            }
            continue;
        }
        if (ch == 3)
        {
            cout << "\n";
            return "";
        }
        if (ch >= 32 && ch <= 126)
        {
            pw.push_back(static_cast<char>(ch));
            cout << '*' << flush;
        }
    }
    return pw;
#else
    if (!isatty(STDIN_FILENO))
    {
        string line;
        getline(cin, line);
        return line;
    }

    termios oldt{};
    tcgetattr(STDIN_FILENO, &oldt);
    termios newt = oldt;
    newt.c_lflag &= static_cast<tcflag_t>(~(ECHO | ICANON));
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);

    string pw;
    char ch = 0;
    while (read(STDIN_FILENO, &ch, 1) == 1)
    {
        if (ch == '\n' || ch == '\r')
        {
            cout << "\n";
            break;
        }
        if (ch == 127 || ch == '\b')
        {
            if (!pw.empty())
            {
                pw.pop_back();
                cout << "\b \b" << flush;
            }
            continue;
        }
        if (ch >= 32 && ch <= 126)
        {
            pw.push_back(ch);
            cout << '*' << flush;
        }
    }

    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    return pw;
#endif
}

int read_int(const string &prompt, int min_val, int max_val)
{
    while (true)
    {
        bool eof = false;
        string raw = trim(read_line(prompt, &eof));
        if (eof)
            return min_val;

        if (!raw.empty())
        {
            try
            {
                size_t pos = 0;
                int value = stoi(raw, &pos);
                if (pos == raw.size() && value >= min_val && value <= max_val)
                    return value;
            }
            catch (...)
            {
            }
        }
        cout << "Invalid input. Enter a number between " << min_val << " and " << max_val << ".\n";
    }
}

void save_all_storage(ins_list lists[5])
{
    sync_to_sqlite(DB_FILE, lists);
    save_instructions_to_file(STORAGE_FILE, lists);
}

void init_app_data(ins_list lists[5])
{
    init_database(DB_FILE);
    init_user_tables(DB_FILE);

    if (load_from_sqlite(DB_FILE, lists) > 0)
        return;

    bool loaded = load_saved_instructions(STORAGE_FILE, lists);
    if (!loaded)
        loaded = load_saved_instructions(LEGACY_STORAGE_FILE, lists);

    if (!loaded)
    {
        if (load_from_reference_txt("instruction.txt", lists))
        {
            lists[2].add_tail("ANA", "Logical AND register with Accumulator.", "ANA B");
            lists[2].add_tail("ORA", "Logical OR register with Accumulator.", "ORA B");
            lists[3].add_tail("JMP", "Unconditional jump to 16-bit memory address.", "JMP 2000H");
            lists[4].add_tail("HLT", "Stops processor execution.", "HLT");
        }
        else
        {
            lists[0].add_tail("MOV", "Copies one register into another.", "MOV B, A");
            lists[1].add_tail("ADD", "Adds a register to A.", "ADD B");
            lists[4].add_tail("HLT", "Stops the processor.", "HLT");
        }
    }
    save_all_storage(lists);
}

// =========================================================
// TAB 1: INSTRUCTION LIBRARY (5 DLLs + SEARCH + CRUD)
// =========================================================
void print_instruction_entry(const ins *node, int idx, const string &cat_name = "")
{
    if (!node)
        return;

    cout << setw(2) << right << idx << ". "
         << left << setw(16) << node->get_syntax()
         << "| Bytes: " << setw(2) << node->get_bytes()
         << "| Flags: " << node->get_flags();
    if (!cat_name.empty())
        cout << " | Category: " << cat_name;
    cout << "\n";

    if (!node->get_description().empty())
        cout << "    Meaning : " << node->get_description() << "\n";
    if (!node->get_action().empty())
        cout << "    Action  : " << node->get_action() << "\n";
    if (!node->get_example().empty())
        cout << "    Example : " << node->get_example() << "\n";
}

void run_library_cli(ins_list lists[5], const Student &student)
{
    while (true)
    {
        int total = 0;
        for (int i = 0; i < 5; ++i)
            total += lists[i].get_size();

        print_header("INSTRUCTION LIBRARY (5 Doubly Linked Lists | Total: " + to_string(total) + ")");
        for (int i = 0; i < 5; ++i)
        {
            cout << "  " << (i + 1) << ". " << left << setw(16) << CATEGORY_NAMES[i]
                 << "(" << lists[i].get_size() << ")\n";
        }
        cout << "  6. View All Categories\n"
             << "  7. Search by Mnemonic / Syntax\n"
             << "  8. Create New Instruction\n"
             << "  9. Update Existing Instruction\n"
             << " 10. Delete Instruction\n"
             << " 11. Sync to SQLite3 & Backup File\n"
             << "  0. Back to Main Menu\n";
        print_line();

        int choice = read_int("Select [0-11]: ", 0, 11);
        if (choice == 0)
            return;

        if (choice >= 1 && choice <= 5)
        {
            int cat = choice - 1;
            print_header(CATEGORY_NAMES[cat] + " (" + to_string(lists[cat].get_size()) + ")");
            if (lists[cat].get_size() == 0)
            {
                cout << "  (No instructions in this category)\n";
            }
            else
            {
                int idx = 1;
                for (ins *curr = lists[cat].get_head(); curr != nullptr; curr = curr->get_next())
                {
                    print_instruction_entry(curr, idx++);
                    cout << "\n";
                }
            }
        }
        else if (choice == 6)
        {
            print_header("ALL INSTRUCTIONS (" + to_string(total) + ")");
            int idx = 1;
            for (int c = 0; c < 5; ++c)
            {
                for (ins *curr = lists[c].get_head(); curr != nullptr; curr = curr->get_next())
                {
                    print_instruction_entry(curr, idx++, CATEGORY_NAMES[c]);
                    cout << "\n";
                }
            }
            if (idx == 1)
                cout << "  (No instructions loaded)\n";
        }
        else if (choice == 7)
        {
            string query = to_upper(trim(read_line("Search mnemonic or syntax (e.g., MOV, ADD): ")));
            if (query.empty())
            {
                cout << "Search query cannot be empty.\n";
                continue;
            }

            print_header("SEARCH RESULTS FOR: " + query);
            int matches = 0;
            for (int c = 0; c < 5; ++c)
            {
                for (ins *curr = lists[c].get_head(); curr != nullptr; curr = curr->get_next())
                {
                    string m_up = to_upper(curr->get_mnemonic());
                    string s_up = to_upper(curr->get_syntax());
                    if (m_up.find(query) != string::npos || s_up.find(query) != string::npos)
                    {
                        print_instruction_entry(curr, ++matches, CATEGORY_NAMES[c]);
                        cout << "\n";
                    }
                }
            }
            if (matches == 0)
                cout << "No matching instruction found.\n";
            else
                cout << "Total matches: " << matches << "\n";
        }
        else if (choice == 8)
        {
            print_header("CREATE NEW INSTRUCTION");
            int cat = read_int("Category (1=Data Transfer, 2=Arithmetic, 3=Logical, 4=Branch, 5=Control): ", 1, 5) - 1;
            string mnem = to_upper(sanitize_pipe(read_line("Mnemonic (required): ")));
            if (mnem.empty())
            {
                cout << "Mnemonic cannot be empty.\n";
                continue;
            }
            string syn = sanitize_pipe(read_line("Syntax (default " + mnem + "): "));
            if (syn.empty())
                syn = mnem;
            string bytes = sanitize_pipe(read_line("Bytes (default 1): "));
            if (bytes.empty())
                bytes = "1";
            string desc = sanitize_pipe(read_line("Meaning: "));
            string act = sanitize_pipe(read_line("Action: "));
            string flg = sanitize_pipe(read_line("Flags (default None): "));
            if (flg.empty())
                flg = "None";
            string ex = sanitize_pipe(read_line("Example: "));

            lists[cat].add_tail(new ins(mnem, syn, bytes, desc, act, flg, ex));
            save_all_storage(lists);
            log_milestone(DB_FILE, student.get_id(), "CRUD_CREATE", "Added: " + syn);
            cout << "Added " << syn << " and saved to SQLite3 & " << STORAGE_FILE << ".\n";
        }
        else if (choice == 9)
        {
            print_header("UPDATE EXISTING INSTRUCTION");
            string target = trim(read_line("Target mnemonic or syntax: "));
            ins *found = nullptr;
            int found_cat = -1;
            for (int i = 0; i < 5; ++i)
            {
                found = lists[i].search_ins(target);
                if (found != nullptr)
                {
                    found_cat = i;
                    break;
                }
            }

            if (found == nullptr)
            {
                cout << "Instruction not found.\n";
                continue;
            }

            print_instruction_entry(found, 1, CATEGORY_NAMES[found_cat]);
            cout << "(Leave a field blank to keep its current value)\n";
            string new_desc = sanitize_pipe(read_line("New Meaning : "));
            string new_flg = sanitize_pipe(read_line("New Flags   : "));
            string new_ex = sanitize_pipe(read_line("New Example : "));

            if (new_desc.empty() && new_flg.empty() && new_ex.empty())
            {
                cout << "No changes made.\n";
                continue;
            }

            lists[found_cat].update_ins(target, new_desc, new_flg, new_ex);
            save_all_storage(lists);
            log_milestone(DB_FILE, student.get_id(), "CRUD_UPDATE", "Updated: " + target);
            cout << "Updated " << target << " and saved to SQLite3 & " << STORAGE_FILE << ".\n";
        }
        else if (choice == 10)
        {
            print_header("DELETE INSTRUCTION");
            string target = trim(read_line("Mnemonic or syntax to delete: "));
            bool removed = false;
            for (int i = 0; i < 5; ++i)
            {
                if (lists[i].delete_ins(target))
                {
                    removed = true;
                    break;
                }
            }

            if (removed)
            {
                save_all_storage(lists);
                log_milestone(DB_FILE, student.get_id(), "CRUD_DELETE", "Deleted: " + target);
                cout << "Deleted " << target << " and synced.\n";
            }
            else
            {
                cout << "Instruction not found.\n";
            }
        }
        else if (choice == 11)
        {
            bool db_ok = sync_to_sqlite(DB_FILE, lists);
            bool file_ok = save_instructions_to_file(STORAGE_FILE, lists);
            cout << (db_ok ? "Synced to " + DB_FILE + ".\n" : "Failed to sync to " + DB_FILE + ".\n");
            cout << (file_ok ? "Saved backup to " + STORAGE_FILE + ".\n" : "Failed to save " + STORAGE_FILE + ".\n");
        }
    }
}

// =========================================================
// TAB 2: EXECUTION SIMULATOR (CODE + QUEUE + UNDO/REDO)
// =========================================================
void print_simulator_state(const Simulator &sim)
{
    const CPU &cpu = sim.get_cpu();

    cout << "  Registers : "
         << "A=" << format_hex8(cpu.A) << "  "
         << "B=" << format_hex8(cpu.B) << "  "
         << "C=" << format_hex8(cpu.C) << "  "
         << "D=" << format_hex8(cpu.D) << "  "
         << "E=" << format_hex8(cpu.E) << "  "
         << "H=" << format_hex8(cpu.H) << "  "
         << "L=" << format_hex8(cpu.L) << "\n";

    cout << "  Flags     : "
         << "S=" << cpu.S << "  "
         << "Z=" << cpu.Z << "  "
         << "AC=" << cpu.AC << "  "
         << "P=" << cpu.P << "  "
         << "CY=" << cpu.CY << "\n";

    cout << "  Last Cmd  : " << cpu.last_cmd
         << "  |  Queue: " << sim.get_queue_size()
         << "  |  Undo: " << sim.get_history_size()
         << "  |  Redo: " << sim.get_redo_size() << "\n";

    const vector<string> &lines = sim.get_loaded_code();
    if (!lines.empty())
    {
        int next_idx = sim.get_executed_count();
        cout << "  Program   :\n";
        for (int i = 0; i < static_cast<int>(lines.size()); ++i)
        {
            if (i == next_idx)
                cout << "    >> " << setw(2) << right << (i + 1) << ": " << lines[static_cast<size_t>(i)] << "   <-- NEXT\n";
            else if (i < next_idx)
                cout << "       " << setw(2) << right << (i + 1) << ": " << lines[static_cast<size_t>(i)] << "   (done)\n";
            else
                cout << "       " << setw(2) << right << (i + 1) << ": " << lines[static_cast<size_t>(i)] << "\n";
        }
    }
}

void print_queue_and_stacks(const Simulator &sim)
{
    print_header("EXECUTION QUEUE (FIFO) & UNDO/REDO STACKS (LIFO)");

    cout << "  Execution Queue (" << sim.get_queue_size() << "):\n";
    queue<string> q_copy = sim.get_queue_copy();
    if (q_copy.empty())
    {
        cout << "    (empty)\n";
    }
    else
    {
        int idx = 1;
        while (!q_copy.empty())
        {
            cout << "    " << idx++ << ". " << q_copy.front() << "\n";
            q_copy.pop();
        }
    }

    cout << "\n  Undo Stack (" << sim.get_history_size() << ") | Redo Stack (" << sim.get_redo_size() << "):\n";
    stack<CPU> s_copy = sim.get_history_copy();
    if (s_copy.empty())
    {
        cout << "    (no undo snapshots)\n";
    }
    else
    {
        while (!s_copy.empty())
        {
            CPU snap = s_copy.top();
            cout << "    Before [" << snap.last_cmd << "] -> A=" << format_hex8(snap.A)
                 << ", B=" << format_hex8(snap.B)
                 << ", C=" << format_hex8(snap.C) << "\n";
            s_copy.pop();
        }
    }
}

void run_simulator_cli(Simulator &sim, const Student &student)
{
    while (true)
    {
        print_header("EXECUTION SIMULATOR (Queue + Undo/Redo Stack)");
        print_simulator_state(sim);
        print_line();
        cout << "  1. Load multi-line 8085 program\n"
             << "  2. Add single instruction to queue\n"
             << "  3. Load sample program (MVI / ADD / INR / HLT)\n"
             << "  4. Step next instruction (Queue Pop)\n"
             << "  5. Run all queued instructions\n"
             << "  6. Undo step\n"
             << "  7. Redo step\n"
             << "  8. View Queue & Undo/Redo stacks\n"
             << "  9. Reset simulator\n"
             << "  0. Back to Main Menu\n";
        print_line();

        int choice = read_int("Select [0-9]: ", 0, 9);
        if (choice == 0)
            return;

        switch (choice)
        {
        case 1:
        {
            cout << "Supported: MVI, MOV, ADD, ADI, SUB, INR, DCR, HLT\n"
                 << "Enter instructions line by line (blank line to finish):\n";
            ostringstream program;
            int line_no = 1;
            while (true)
            {
                bool eof = false;
                string line = read_line("  " + to_string(line_no) + " > ", &eof);
                if (eof || trim(line).empty())
                    break;
                program << line << "\n";
                line_no++;
            }

            string prog_text = program.str();
            if (trim(prog_text).empty())
            {
                cout << "No instructions entered.\n";
                break;
            }

            string err;
            int count = 0;
            if (sim.load_program(prog_text, err, count))
            {
                cout << "Loaded " << count << " instruction(s) into Queue.\n";
                if (count > 0)
                {
                    log_milestone(DB_FILE, student.get_id(), "SIMULATOR",
                                  "Loaded " + to_string(count) + " instructions in CLI");
                }
            }
            else
            {
                cout << "ERROR: " << err << "\n";
            }
            break;
        }
        case 2:
        {
            cout << "Supported: MVI, MOV, ADD, ADI, SUB, INR, DCR, HLT\n";
            string line = trim(read_line("Instruction (e.g. MVI A, 25H): "));
            if (line.empty())
            {
                cout << "No instruction entered.\n";
                break;
            }
            string err = sim.validate_line(line);
            if (!err.empty())
            {
                cout << "Syntax Error: " << err << "\n";
            }
            else
            {
                sim.add_instruction(line);
                cout << "Queued: " << to_upper(line) << "\n";
            }
            break;
        }
        case 3:
        {
            const string sample =
                "MVI A, 25H\n"
                "MVI B, 14H\n"
                "ADD B\n"
                "INR A\n"
                "HLT\n";
            string err;
            int count = 0;
            if (sim.load_program(sample, err, count))
            {
                cout << "Loaded sample program (" << count << " instructions).\n";
                log_milestone(DB_FILE, student.get_id(), "SIMULATOR",
                              "Loaded sample program (" + to_string(count) + " instructions)");
            }
            else
            {
                cout << "ERROR: " << err << "\n";
            }
            break;
        }
        case 4:
        {
            if (sim.step_next())
            {
                cout << "Executed: " << sim.get_cpu().last_cmd << "\n";
            }
            else
            {
                cout << "ERROR: " << sim.get_last_error() << "\n";
            }
            break;
        }
        case 5:
        {
            int steps = 0;
            bool had_err = false;
            while (sim.get_queue_size() > 0 || sim.get_redo_size() > 0)
            {
                if (!sim.step_next())
                {
                    cout << "ERROR: " << sim.get_last_error() << "\n";
                    had_err = true;
                    break;
                }
                steps++;
                if (sim.get_cpu().last_cmd == "HLT")
                    break;
            }
            if (!had_err)
            {
                if (steps == 0)
                    cout << "Queue is empty. Load instructions first.\n";
                else
                    cout << "Executed " << steps << " instruction(s).\n";
            }
            break;
        }
        case 6:
        {
            if (sim.undo())
                cout << "Undid step. Restored previous CPU state.\n";
            else
                cout << "ERROR: " << sim.get_last_error() << "\n";
            break;
        }
        case 7:
        {
            if (sim.redo())
                cout << "Redid step: " << sim.get_cpu().last_cmd << "\n";
            else
                cout << "ERROR: " << sim.get_last_error() << "\n";
            break;
        }
        case 8:
            print_queue_and_stacks(sim);
            break;
        case 9:
            sim.reset();
            cout << "Simulator reset.\n";
            break;
        }
    }
}

// =========================================================
// TAB 3: KNOWLEDGE QUIZ
// =========================================================
void run_quiz_cli(const vector<QuizItem> &bank, const Student &student)
{
    if (bank.empty())
    {
        cout << "Quiz bank is empty. Check question.txt and answer.txt.\n";
        return;
    }

    print_header("8085 KNOWLEDGE QUIZ (Bank Loaded: " + to_string(bank.size()) + ")");
    cout << "  1. 5 Questions\n"
         << "  2. 10 Questions\n"
         << "  3. 20 Questions\n"
         << "  0. Back to Main Menu\n";
    print_line();

    int opt = read_int("Select [0-3]: ", 0, 3);
    if (opt == 0)
        return;

    int count = (opt == 1) ? 5 : (opt == 2) ? 10 : 20;
    vector<QuizItem> session = start_random_quiz(bank, count);

    int score = 0;
    int answered = 0;
    for (size_t i = 0; i < session.size(); ++i)
    {
        const QuizItem &item = session[i];
        cout << "\n";
        print_line();
        cout << "Q" << (i + 1) << "/" << session.size()
             << " (Bank #" << item.number << "): " << item.question << "\n";
        for (int o = 0; o < 4; ++o)
        {
            cout << "  " << static_cast<char>('A' + o) << ") " << item.options[o] << "\n";
        }

        char picked = '\0';
        bool quit_early = false;
        while (true)
        {
            bool eof = false;
            string input = to_upper(trim(read_line("Answer (A/B/C/D, or Q to quit): ", &eof)));
            if (eof || input == "Q")
            {
                quit_early = true;
                break;
            }
            if (input.size() == 1 && input[0] >= 'A' && input[0] <= 'D')
            {
                picked = input[0];
                break;
            }
            cout << "Please enter A, B, C, D, or Q.\n";
        }

        if (quit_early)
            break;

        answered++;
        int picked_idx = picked - 'A';
        if (picked_idx == item.correct_index)
        {
            ++score;
            cout << "[Correct] ";
        }
        else
        {
            cout << "[Incorrect - Answer: " << item.correct_letter << ") "
                 << item.options[item.correct_index] << "] ";
        }
        if (!item.explanation.empty())
            cout << item.explanation;
        cout << "\n";
    }

    if (answered == 0)
    {
        cout << "\nQuiz cancelled.\n";
        return;
    }

    string score_str = to_string(score) + "/" + to_string(answered);
    int pct = (score * 100) / answered;
    print_header("QUIZ RESULT");
    cout << "  Final Score : " << score_str << " (" << pct << "%)\n";

    if (student.get_id() > 0)
    {
        log_milestone(DB_FILE, student.get_id(), "QUIZ",
                      "Completed 8085 Quiz (" + to_string(answered) + " Qs)", score_str);
        cout << "  Saved to SQLite3 milestones.\n";
    }
}

// =========================================================
// LOGIN / SIGN UP PORTAL
// =========================================================
bool run_auth_cli(Student &current_student)
{
    current_student = Student();
    while (current_student.get_id() <= 0)
    {
        print_header("INTEL 8085A INSTRUCTION LEARNING SIMULATOR (CLI)");
        cout << "  1. Log In\n"
             << "  2. Sign Up\n"
             << "  3. Continue as Guest\n"
             << "  0. Exit\n";
        print_line();

        int auth = read_int("Select [0-3]: ", 0, 3);
        if (auth == 0)
            return false;

        if (auth == 1)
        {
            string u = trim(read_line("Username: "));
            string p = trim(read_password("Password: "));
            if (!login_student(DB_FILE, u, p, current_student))
                cout << "Invalid username or password.\n";
            else
                cout << "Welcome back, " << current_student.get_username()
                     << "! Daily Streak: " << current_student.get_streak() << " day(s).\n";
        }
        else if (auth == 2)
        {
            string u = trim(read_line("New username: "));
            string p = trim(read_password("New password: "));
            if (!signup_student(DB_FILE, u, p, current_student))
                cout << "Username already taken or empty.\n";
            else
                cout << "Account created! Logged in as " << current_student.get_username() << ".\n";
        }
        else if (auth == 3)
        {
            current_student = Student(0, "guest", 0, "", "");
            return true;
        }
    }
    return true;
}

} // namespace

int main()
{
    ins_list lists[5];
    init_app_data(lists);

    vector<QuizItem> quiz_bank = load_quiz_bank("question.txt", "answer.txt");

    Student current_student;
    if (!run_auth_cli(current_student))
        return 0;

    Simulator sim;
    while (true)
    {
        string header = "MAIN MENU | Student: " + current_student.get_username();
        if (current_student.get_id() > 0)
            header += " | Streak: " + to_string(current_student.get_streak()) + " day(s)";
        else
            header += " (Guest)";

        print_header(header);
        cout << "  1. Instruction Library (DLL & CRUD)\n"
             << "  2. Execution Simulator (Queue & Undo/Redo Stack)\n"
             << "  3. Knowledge Quiz\n"
             << "  4. Milestones & Streak\n"
             << "  5. Log Out / Switch Account\n"
             << "  0. Exit\n";
        print_line();

        int choice = read_int("Select [0-5]: ", 0, 5);
        if (choice == 0)
            break;

        switch (choice)
        {
        case 1:
            run_library_cli(lists, current_student);
            break;
        case 2:
            run_simulator_cli(sim, current_student);
            break;
        case 3:
            run_quiz_cli(quiz_bank, current_student);
            break;
        case 4:
            if (current_student.get_id() > 0)
                show_student_milestones(DB_FILE, current_student);
            else
                cout << "Guest accounts do not save milestones in SQLite3.\n";
            break;
        case 5:
            if (current_student.get_id() > 0)
                log_milestone(DB_FILE, current_student.get_id(), "LOGOUT", "Logged out from CLI");
            sim.reset();
            if (!run_auth_cli(current_student))
                return 0;
            break;
        }
    }

    return 0;
}
