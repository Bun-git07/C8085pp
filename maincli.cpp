#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <limits>
#include <cctype>

#include "class.hpp"
#include "behave.hpp"
#include "db.hpp"
#include "user.hpp"
#include "quiz.hpp"

using namespace std;

namespace
{

    const string DB_NAME = "instructions.db";

    void clear_stdin()
    {
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
    }

    int read_int(const string &prompt, int min_val, int max_val)
    {
        while (true)
        {
            cout << prompt;
            int value = 0;
            if (cin >> value && value >= min_val && value <= max_val)
            {
                clear_stdin();
                return value;
            }
            cout << "Enter a number between " << min_val << " and " << max_val << ".\n";
            clear_stdin();
        }
    }

    string read_line(const string &prompt)
    {
        cout << prompt;
        string line;
        getline(cin, line);
        return line;
    }

    void run_simulator_cli(Simulator &sim, const Student &student)
    {
        while (true)
        {
            cout << "\n[Execution Simulator - Queue/Undo Stack]\n"
                 << "Queued: " << sim.get_queue_size()
                 << " | Undo states: " << sim.get_history_size() << "\n"
                 << "1. Add instruction to queue\n"
                 << "2. Load sample program (MVI/ADD/INR/HLT)\n"
                 << "3. Step next instruction\n"
                 << "4. Undo last instruction\n"
                 << "5. Show CPU registers & flags\n"
                 << "6. Reset simulator\n"
                 << "0. Back\n";

            int choice = read_int("Select: ", 0, 6);
            if (choice == 0)
                return;

            switch (choice)
            {
            case 1:
            {
                string line = read_line("Instruction (e.g. MVI A, 0A, ADD B, INR A, HLT): ");
                sim.add_instruction(line);
                break;
            }
            case 2:
            {
                vector<string> prog = {
                    "MVI A, 0A",
                    "MVI B, 05",
                    "ADD B",
                    "INR A",
                    "HLT"};
                for (const string &op : prog)
                    sim.add_instruction(op);
                cout << "Queued " << prog.size() << " instructions.\n";
                break;
            }
            case 3:
                sim.step_next();
                if (student.get_id() > 0)
                {
                    log_milestone(DB_NAME, student.get_id(), "SIM_STEP", sim.get_cpu().last_cmd);
                }
                break;
            case 4:
                sim.undo();
                break;
            case 5:
                sim.show_cpu();
                break;
            case 6:
                sim.reset();
                cout << "Simulator reset.\n";
                break;
            }
        }
    }

    void run_library_cli(ins_list lists[5], const Student &student)
    {
        const string cat_names[5] = {
            "Data Transfer", "Arithmetic", "Logical", "Branch", "Control"};

        while (true)
        {
            cout << "\n[Instruction Library - 5 Doubly Linked Lists]\n";
            for (int i = 0; i < 5; ++i)
            {
                cout << (i + 1) << ". " << cat_names[i] << " (" << lists[i].get_size() << ")\n";
            }
            cout << "6. Search mnemonic/syntax\n"
                 << "7. Insert instruction\n"
                 << "8. Delete instruction\n"
                 << "9. Sync to SQLite & backup file\n"
                 << "0. Back\n";

            int choice = read_int("Select: ", 0, 9);
            if (choice == 0)
                return;

            if (choice >= 1 && choice <= 5)
            {
                cout << "\n--- " << cat_names[choice - 1] << " ---\n";
                lists[choice - 1].print_all();
            }
            else if (choice == 6)
            {
                string q = read_line("Mnemonic or syntax: ");
                int matches = 0;
                for (int i = 0; i < 5; ++i)
                    matches += lists[i].print_matches(q);
                if (matches == 0)
                    cout << "No matching instruction found.\n";
            }
            else if (choice == 7)
            {
                int cat = read_int("Category (0=Data, 1=Arith, 2=Logic, 3=Branch, 4=Control): ", 0, 4);
                string mnem = to_upper(trim(read_line("Mnemonic: ")));
                string syn = trim(read_line("Syntax: "));
                string bytes = trim(read_line("Bytes (default 1): "));
                if (bytes.empty())
                    bytes = "1";
                string desc = read_line("Description: ");
                string act = read_line("Action: ");
                string flg = read_line("Flags: ");
                if (flg.empty())
                    flg = "None";
                string ex = read_line("Example: ");

                lists[cat].add_tail(new ins(mnem, syn.empty() ? mnem : syn, bytes, desc, act, flg, ex));
                sync_to_sqlite(DB_NAME, lists);
                save_instructions_to_file("instructions_backup.txt", lists);
                if (student.get_id() > 0)
                {
                    log_milestone(DB_NAME, student.get_id(), "LIB_ADD", "Added " + mnem);
                }
                cout << "Added and synced.\n";
            }
            else if (choice == 8)
            {
                string target = read_line("Mnemonic or syntax to delete: ");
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
                    sync_to_sqlite(DB_NAME, lists);
                    save_instructions_to_file("instructions_backup.txt", lists);
                    if (student.get_id() > 0)
                    {
                        log_milestone(DB_NAME, student.get_id(), "LIB_DEL", "Deleted " + to_upper(trim(target)));
                    }
                    cout << "Deleted and synced.\n";
                }
                else
                {
                    cout << "Instruction not found.\n";
                }
            }
            else if (choice == 9)
            {
                if (sync_to_sqlite(DB_NAME, lists))
                    cout << "Synced to " << DB_NAME << ".\n";
                if (save_instructions_to_file("instructions_backup.txt", lists))
                {
                    cout << "Saved instructions_backup.txt.\n";
                }
            }
        }
    }

    void run_quiz_cli(const vector<QuizItem> &bank, const Student &student)
    {
        if (bank.empty())
        {
            cout << "Quiz bank is empty. Check question.txt and answer.txt.\n";
            return;
        }

        cout << "\n[Knowledge Quiz - Bank Loaded: " << bank.size() << "]\n"
             << "1. 5 questions\n"
             << "2. 10 questions\n"
             << "3. 20 questions\n"
             << "0. Cancel\n";

        int opt = read_int("Select: ", 0, 3);
        if (opt == 0)
            return;

        int count = (opt == 1) ? 5 : (opt == 2) ? 10
                                                : 20;
        vector<QuizItem> session = start_random_quiz(bank, count);

        int score = 0;
        for (size_t i = 0; i < session.size(); ++i)
        {
            const QuizItem &item = session[i];
            cout << "\nQ" << (i + 1) << "/" << session.size()
                 << " (#" << item.number << "): " << item.question << "\n";
            for (int o = 0; o < 4; ++o)
            {
                cout << "  " << static_cast<char>('A' + o) << ") " << item.options[o] << "\n";
            }

            string input;
            char picked = '\0';
            while (true)
            {
                input = to_upper(trim(read_line("Answer (A/B/C/D): ")));
                if (input.size() == 1 && input[0] >= 'A' && input[0] <= 'D')
                {
                    picked = input[0];
                    break;
                }
                cout << "Please enter A, B, C, or D.\n";
            }

            int picked_idx = picked - 'A';
            if (picked_idx == item.correct_index)
            {
                ++score;
                cout << "Correct!\n";
            }
            else
            {
                cout << "Incorrect. Correct answer: " << item.correct_letter << ")\n";
            }
            if (!item.explanation.empty())
            {
                cout << "Explanation: " << item.explanation << "\n";
            }
        }

        string score_str = to_string(score) + "/" + to_string(session.size());
        cout << "\nFinal Score: " << score_str << "\n";
        if (student.get_id() > 0)
        {
            log_milestone(DB_NAME, student.get_id(), "QUIZ",
                          "Completed " + to_string(session.size()) + "-question quiz", score_str);
        }
    }

} // namespace

int main()
{
    init_database(DB_NAME);
    init_user_tables(DB_NAME);

    ins_list lists[5];
    int loaded = load_from_sqlite(DB_NAME, lists);
    if (loaded <= 0)
    {
        if (!load_saved_instructions("instructions_backup.txt", lists))
        {
            load_from_reference_txt("instruction.txt", lists);
        }
        sync_to_sqlite(DB_NAME, lists);
    }

    vector<QuizItem> quiz_bank = load_quiz_bank("question.txt", "answer.txt");

    Student current_student;
    while (current_student.get_id() <= 0)
    {
        cout << "\n=== 8085 Instruction Learning Simulator (CLI) ===\n"
             << "1. Login\n"
             << "2. Sign Up\n"
             << "3. Continue as Guest\n"
             << "0. Exit\n";

        int auth = read_int("Select: ", 0, 3);
        if (auth == 0)
            return 0;

        if (auth == 1)
        {
            string u = read_line("Username: ");
            string p = read_line("Password: ");
            if (!login_student(DB_NAME, u, p, current_student))
            {
                cout << "Invalid credentials.\n";
            }
        }
        else if (auth == 2)
        {
            string u = read_line("New username: ");
            string p = read_line("New password: ");
            if (!signup_student(DB_NAME, u, p, current_student))
            {
                cout << "Could not create account (username may already exist).\n";
            }
        }
        else if (auth == 3)
        {
            current_student = Student(0, "guest", 0, "", "");
            break;
        }
    }

    Simulator sim;
    while (true)
    {
        cout << "\n=== Main Menu (" << current_student.get_username() << ") ===\n"
             << "1. Execution Simulator\n"
             << "2. Instruction Library\n"
             << "3. Knowledge Quiz\n"
             << "4. Profile, Streak & Milestones\n"
             << "0. Exit\n";

        int choice = read_int("Select: ", 0, 4);
        if (choice == 0)
            break;

        switch (choice)
        {
        case 1:
            run_simulator_cli(sim, current_student);
            break;
        case 2:
            run_library_cli(lists, current_student);
            break;
        case 3:
            run_quiz_cli(quiz_bank, current_student);
            break;
        case 4:
            if (current_student.get_id() > 0)
            {
                show_student_milestones(DB_NAME, current_student);
            }
            else
            {
                cout << "Guest accounts do not save milestones in SQLite.\n";
            }
            break;
        }
    }

    return 0;
}