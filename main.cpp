#include "imgui/imgui.h"
#include "imgui/imgui_impl_glfw.h"
#include "imgui/imgui_impl_opengl3.h"
#include <GLFW/glfw3.h>

#include "behave.hpp"
#include "class.hpp"
#include "db.hpp"
#include "quiz.hpp"
#include "user.hpp"

#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace std;

// App constants
const string DB_FILE = "instructions.db";
const string STORAGE_FILE = "custom_instructions.txt";
const char *CATEGORY_NAMES[5] = {"Data Transfer", "Arithmetic", "Logical", "Branch", "Control"};

// Reusable theme colors
const ImVec4 COLOR_GOLD(0.96f, 0.62f, 0.04f, 1.0f);
const ImVec4 COLOR_GREEN(0.30f, 0.85f, 0.55f, 1.0f);
const ImVec4 COLOR_RED(0.95f, 0.35f, 0.35f, 1.0f);
const ImVec4 COLOR_BLUE(0.38f, 0.65f, 0.98f, 1.0f);
const ImVec4 COLOR_MUTED(0.60f, 0.65f, 0.72f, 1.0f);

// Holds all application state in one place so functions stay clean and simple
struct AppState
{
    // Data layer
    ins_list lists[5];

    // Login state
    bool logged_in = false;
    Student student;
    char auth_user[64] = "";
    char auth_pass[64] = "";
    string auth_msg;

    // Tab 1: Instruction Library & CRUD state
    int selected_cat = 0; // 0..4 = category, 5 = All
    char search_buf[64] = "";
    int new_cat = 0;
    char new_mnem[32] = "", new_syn[64] = "", new_bytes[16] = "1";
    char new_desc[256] = "", new_act[128] = "", new_flg[64] = "None", new_ex[64] = "";
    char edit_target[64] = "", edit_desc[256] = "", edit_flg[64] = "", edit_ex[64] = "";
    string crud_status;

    // Tab 2: Execution Simulator state
    Simulator sim;
    char code_buf[1024] = "MVI A, 25H\nMVI B, 14H\nADD B\n";
    string sim_log = "Ready. Click 'Load into Queue' to begin.";
    string sim_error;

    // Tab 3: Knowledge Quiz state
    vector<QuizItem> quiz_bank;
    int quiz_len_idx = 0;
    int quiz_length = 5;
    vector<QuizItem> active_quiz;
    vector<int> quiz_answers;
    bool quiz_submitted = false;
    int quiz_score = 0;
};

// Save all 5 instruction lists to SQLite3 and text backup
void save_all_storage(ins_list lists[5])
{
    sync_to_sqlite(DB_FILE, lists);
    save_instructions_to_file(STORAGE_FILE, lists);
}

// Initialize SQLite3 tables and load instructions (seed from instruction.txt on first run)
void init_app_data(AppState &app)
{
    init_database(DB_FILE);
    init_user_tables(DB_FILE);

    if (load_from_sqlite(DB_FILE, app.lists) <= 0)
    {
        if (load_from_reference_txt("instruction.txt", app.lists))
        {
            app.lists[2].add_tail("ANA", "Logical AND register with Accumulator.", "ANA B");
            app.lists[2].add_tail("ORA", "Logical OR register with Accumulator.", "ORA B");
            app.lists[3].add_tail("JMP", "Unconditional jump to 16-bit memory address.", "JMP 2000H");
            app.lists[4].add_tail("HLT", "Stops processor execution.", "HLT");
        }
        else
        {
            app.lists[0].add_tail("MOV", "Copies one register into another.", "MOV B, A");
            app.lists[1].add_tail("ADD", "Adds a register to A.", "ADD B");
            app.lists[4].add_tail("HLT", "Stops the processor.", "HLT");
        }
        save_all_storage(app.lists);
    }

    // Load quiz bank once
    app.quiz_bank = load_quiz_bank("question.txt", "answer.txt");
    app.active_quiz = start_random_quiz(app.quiz_bank, app.quiz_length);
    app.quiz_answers.assign(app.active_quiz.size(), -1);
}

// Set up dark 8085 theme and a larger, easier-to-read font
void apply_theme(ImGuiIO &io)
{
    // Try loading a crisp Windows TrueType font at 20px; fall back to scaled default font
    const char *win_font = "C:\\Windows\\Fonts\\segoeui.ttf";
    ifstream font_check(win_font);
    if (font_check.good())
    {
        io.Fonts->AddFontFromFileTTF(win_font, 20.0f);
    }
    else
    {
        io.Fonts->AddFontDefault();
        io.FontGlobalScale = 1.45f;
    }

    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.FrameRounding = 5.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 5.0f;
    style.FramePadding = ImVec2(10, 6);
    style.ItemSpacing = ImVec2(10, 8);

    ImVec4 *c = style.Colors;
    c[ImGuiCol_WindowBg]      = ImVec4(0.07f, 0.09f, 0.15f, 1.00f);
    c[ImGuiCol_ChildBg]       = ImVec4(0.11f, 0.15f, 0.22f, 1.00f);
    c[ImGuiCol_FrameBg]       = ImVec4(0.15f, 0.20f, 0.29f, 1.00f);
    c[ImGuiCol_FrameBgHovered]= ImVec4(0.22f, 0.29f, 0.41f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.85f, 0.47f, 0.02f, 1.00f);
    c[ImGuiCol_Button]        = ImVec4(0.15f, 0.39f, 0.92f, 1.00f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.23f, 0.51f, 0.96f, 1.00f);
    c[ImGuiCol_ButtonActive]  = ImVec4(0.85f, 0.47f, 0.02f, 1.00f);
    c[ImGuiCol_Tab]           = ImVec4(0.12f, 0.16f, 0.24f, 1.00f);
    c[ImGuiCol_TabHovered]    = ImVec4(0.85f, 0.47f, 0.02f, 0.85f);
    c[ImGuiCol_TabSelected]   = ImVec4(0.85f, 0.47f, 0.02f, 1.00f);
    c[ImGuiCol_Header]        = ImVec4(0.85f, 0.47f, 0.02f, 0.45f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.85f, 0.47f, 0.02f, 0.70f);
}

// Helper: draw a button with custom colors (used for Undo & Redo)
bool colored_button(const char *label, ImVec2 size, ImVec4 normal, ImVec4 hovered, ImVec4 active)
{
    ImGui::PushStyleColor(ImGuiCol_Button, normal);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hovered);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, active);
    bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(3);
    return clicked;
}

// =========================================================
// LOGIN / SIGN UP PORTAL
// =========================================================
void draw_login_screen(AppState &app, ImVec2 display_size)
{
    const float card_w = 500.0f;
    const float card_h = 340.0f;
    ImGui::SetCursorPos(ImVec2((display_size.x - card_w) * 0.5f, (display_size.y - card_h) * 0.5f));

    ImGui::BeginChild("AuthCard", ImVec2(card_w, card_h), true);
    ImGui::TextColored(COLOR_GOLD, "INTEL 8085A LEARNING SIMULATOR");
    ImGui::TextDisabled("Student Account Portal (SQLite3 + Streaks)");
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::InputText("Username", app.auth_user, sizeof(app.auth_user));
    ImGui::InputText("Password", app.auth_pass, sizeof(app.auth_pass), ImGuiInputTextFlags_Password);
    ImGui::Spacing();

    float btn_w = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;
    if (ImGui::Button("Log In", ImVec2(btn_w, 40)))
    {
        if (login_student(DB_FILE, trim(app.auth_user), trim(app.auth_pass), app.student))
        {
            app.logged_in = true;
            app.auth_msg.clear();
        }
        else
        {
            app.auth_msg = "Invalid username or password.";
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Sign Up", ImVec2(btn_w, 40)))
    {
        if (signup_student(DB_FILE, trim(app.auth_user), trim(app.auth_pass), app.student))
        {
            app.logged_in = true;
            app.auth_msg.clear();
        }
        else
        {
            app.auth_msg = "Username already taken or empty.";
        }
    }

    if (!app.auth_msg.empty())
    {
        ImGui::Spacing();
        ImGui::TextColored(COLOR_RED, "%s", app.auth_msg.c_str());
    }
    ImGui::EndChild();
}

// =========================================================
// TOP STATUS BAR
// =========================================================
void draw_top_bar(AppState &app)
{
    ImGui::TextColored(COLOR_GOLD, "8085 INSTRUCTION LEARNING SIMULATOR");
    ImGui::SameLine(ImGui::GetWindowWidth() - 520.0f);
    ImGui::Text("Student: %s  |  Streak: %d day(s)",
                app.student.get_username().c_str(), app.student.get_streak());
    ImGui::SameLine();
    if (ImGui::SmallButton("Log Out"))
    {
        log_milestone(DB_FILE, app.student.get_id(), "LOGOUT", "Logged out from GUI");
        app.logged_in = false;
        memset(app.auth_pass, 0, sizeof(app.auth_pass));
    }
    ImGui::Separator();
}

// =========================================================
// TAB 1: INSTRUCTION LIBRARY (DLL + SEARCH + CRUD)
// =========================================================
void draw_library_tab(AppState &app)
{
    // Left Panel: Search & Table
    float left_w = ImGui::GetContentRegionAvail().x * 0.62f;
    ImGui::BeginChild("LeftList", ImVec2(left_w, 0), true);

    ImGui::SetNextItemWidth(280);
    ImGui::InputTextWithHint("##search", "Search mnemonic (e.g., MOV, ADD)...", app.search_buf, sizeof(app.search_buf));
    ImGui::SameLine();
    const char *filter_opts[6] = {"Data Transfer", "Arithmetic", "Logical", "Branch", "Control", "All Categories"};
    ImGui::SetNextItemWidth(200);
    ImGui::Combo("Category", &app.selected_cat, filter_opts, 6);
    ImGui::Spacing();

    if (ImGui::BeginTable("InsTable", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY))
    {
        ImGui::TableSetupColumn("Syntax", ImGuiTableColumnFlags_WidthFixed, 140);
        ImGui::TableSetupColumn("Bytes", ImGuiTableColumnFlags_WidthFixed, 60);
        ImGui::TableSetupColumn("Flags", ImGuiTableColumnFlags_WidthFixed, 120);
        ImGui::TableSetupColumn("Meaning", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 85);
        ImGui::TableHeadersRow();

        string query = to_upper(trim(app.search_buf));
        int start_c = (app.selected_cat == 5) ? 0 : app.selected_cat;
        int end_c   = (app.selected_cat == 5) ? 4 : app.selected_cat;

        for (int c = start_c; c <= end_c; c++)
        {
            ins *curr = app.lists[c].get_head();
            while (curr != nullptr)
            {
                ins *next_ptr = curr->get_next(); // Save next pointer before possible delete
                string m_up = to_upper(curr->get_mnemonic());
                string s_up = to_upper(curr->get_syntax());

                if (query.empty() || m_up.find(query) != string::npos || s_up.find(query) != string::npos)
                {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextColored(COLOR_GOLD, "%s", curr->get_syntax().c_str());

                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%s", curr->get_bytes().c_str());

                    ImGui::TableSetColumnIndex(2);
                    ImGui::Text("%s", curr->get_flags().c_str());

                    ImGui::TableSetColumnIndex(3);
                    ImGui::TextWrapped("%s (Ex: %s)", curr->get_description().c_str(), curr->get_example().c_str());

                    ImGui::TableSetColumnIndex(4);
                    ImGui::PushID(curr);
                    if (ImGui::SmallButton("Delete"))
                    {
                        string del_syn = curr->get_syntax();
                        app.lists[c].delete_ins(del_syn);
                        save_all_storage(app.lists);
                        log_milestone(DB_FILE, app.student.get_id(), "CRUD_DELETE", "Deleted: " + del_syn);
                        app.crud_status = "Deleted " + del_syn;
                    }
                    ImGui::PopID();
                }
                curr = next_ptr;
            }
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // Right Panel: Create & Update Forms
    ImGui::BeginChild("RightCRUD", ImVec2(0, 0), true);
    ImGui::TextColored(COLOR_GOLD, "CREATE NEW INSTRUCTION");
    ImGui::Combo("Target List", &app.new_cat, CATEGORY_NAMES, 5);
    ImGui::InputText("Mnemonic", app.new_mnem, sizeof(app.new_mnem));
    ImGui::InputText("Syntax", app.new_syn, sizeof(app.new_syn));
    ImGui::InputText("Bytes", app.new_bytes, sizeof(app.new_bytes));
    ImGui::InputText("Meaning", app.new_desc, sizeof(app.new_desc));
    ImGui::InputText("Action", app.new_act, sizeof(app.new_act));
    ImGui::InputText("Flags", app.new_flg, sizeof(app.new_flg));
    ImGui::InputText("Example", app.new_ex, sizeof(app.new_ex));

    if (ImGui::Button("Add & Save to SQLite3", ImVec2(-1, 38)))
    {
        if (strlen(app.new_mnem) > 0 && strlen(app.new_syn) > 0)
        {
            app.lists[app.new_cat].add_tail(new ins(
                app.new_mnem, app.new_syn, app.new_bytes,
                app.new_desc, app.new_act, app.new_flg, app.new_ex));
            save_all_storage(app.lists);
            log_milestone(DB_FILE, app.student.get_id(), "CRUD_CREATE", string("Added: ") + app.new_syn);
            app.crud_status = string("Added ") + app.new_syn;
            memset(app.new_mnem, 0, sizeof(app.new_mnem));
            memset(app.new_syn, 0, sizeof(app.new_syn));
            memset(app.new_desc, 0, sizeof(app.new_desc));
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextColored(COLOR_GOLD, "UPDATE EXISTING INSTRUCTION");
    ImGui::InputText("Target Syntax", app.edit_target, sizeof(app.edit_target));
    ImGui::InputText("New Meaning", app.edit_desc, sizeof(app.edit_desc));
    ImGui::InputText("New Flags", app.edit_flg, sizeof(app.edit_flg));
    ImGui::InputText("New Example", app.edit_ex, sizeof(app.edit_ex));

    if (ImGui::Button("Update Record", ImVec2(-1, 38)))
    {
        bool ok = false;
        for (int i = 0; i < 5; i++)
        {
            if (app.lists[i].update_ins(app.edit_target, app.edit_desc, app.edit_flg, app.edit_ex))
            {
                ok = true;
                break;
            }
        }
        if (ok)
        {
            save_all_storage(app.lists);
            log_milestone(DB_FILE, app.student.get_id(), "CRUD_UPDATE", string("Updated: ") + app.edit_target);
            app.crud_status = string("Updated ") + app.edit_target;
        }
        else
        {
            app.crud_status = "Instruction not found.";
        }
    }

    if (!app.crud_status.empty())
    {
        ImGui::Spacing();
        ImGui::TextColored(COLOR_GREEN, "%s", app.crud_status.c_str());
    }
    ImGui::EndChild();
}

// =========================================================
// TAB 2: EXECUTION SIMULATOR (CODE + QUEUE + UNDO/REDO STACK)
// =========================================================
void draw_simulator_tab(AppState &app)
{
    // Left Panel: Assembly Code Editor & Controls
    float left_w = ImGui::GetContentRegionAvail().x * 0.38f;
    ImGui::BeginChild("SimEditor", ImVec2(left_w, 0), true);
    ImGui::TextColored(COLOR_GOLD, "8085 ASSEMBLY CODE");
    ImGui::TextDisabled("Supported: MVI, MOV, ADD, ADI, SUB, INR, DCR, HLT");
    ImGui::InputTextMultiline("##code", app.code_buf, sizeof(app.code_buf), ImVec2(-1, 240));

    // Load & validate program
    if (ImGui::Button("Load into Queue", ImVec2(-1, 40)))
    {
        string err;
        int count = 0;
        if (app.sim.load_program(app.code_buf, err, count))
        {
            app.sim_error.clear();
            app.sim_log = "Loaded " + to_string(count) + " instruction(s) into Queue.";
            if (count > 0)
            {
                log_milestone(DB_FILE, app.student.get_id(), "SIMULATOR",
                              "Loaded " + to_string(count) + " instructions in GUI");
            }
        }
        else
        {
            app.sim_error = err;
            app.sim_log = "Program not loaded. Please fix the syntax error.";
        }
    }

    // Step Next button
    if (ImGui::Button("Step Next (Queue Pop)", ImVec2(-1, 40)))
    {
        if (app.sim.step_next())
        {
            app.sim_error.clear();
            app.sim_log = "Executed: " + app.sim.get_cpu().last_cmd;
        }
        else
        {
            app.sim_error = app.sim.get_last_error();
        }
    }

    // Colored Undo (Warm Orange) & Redo (Emerald Green) buttons
    float half_w = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;
    if (colored_button("Undo Step", ImVec2(half_w, 40),
                       ImVec4(0.85f, 0.45f, 0.05f, 1.0f),
                       ImVec4(0.95f, 0.55f, 0.15f, 1.0f),
                       ImVec4(0.72f, 0.35f, 0.02f, 1.0f)))
    {
        if (app.sim.undo())
        {
            app.sim_error.clear();
            app.sim_log = "Undid step. Restored previous CPU state.";
        }
        else
        {
            app.sim_error = app.sim.get_last_error();
        }
    }
    ImGui::SameLine();
    if (colored_button("Redo Step", ImVec2(half_w, 40),
                       ImVec4(0.10f, 0.62f, 0.42f, 1.0f),
                       ImVec4(0.15f, 0.75f, 0.52f, 1.0f),
                       ImVec4(0.08f, 0.50f, 0.34f, 1.0f)))
    {
        if (app.sim.redo())
        {
            app.sim_error.clear();
            app.sim_log = "Redid step: " + app.sim.get_cpu().last_cmd;
        }
        else
        {
            app.sim_error = app.sim.get_last_error();
        }
    }

    // Status & Syntax Error Feedback
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (!app.sim_error.empty())
    {
        ImGui::TextColored(COLOR_RED, "ERROR FEEDBACK:");
        ImGui::PushStyleColor(ImGuiCol_Text, COLOR_RED);
        ImGui::TextWrapped("%s", app.sim_error.c_str());
        ImGui::PopStyleColor();
    }
    else
    {
        ImGui::TextColored(COLOR_GREEN, "Status:");
        ImGui::TextWrapped("%s", app.sim_log.c_str());
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // Right Panel: Live Registers, Flags, Simulator Code, Queue & Stack
    ImGui::BeginChild("SimInspector", ImVec2(0, 0), true);
    const CPU &cpu = app.sim.get_cpu();

    // 1. Registers
    ImGui::TextColored(COLOR_GOLD, "8085 CPU REGISTERS (HEX)");
    if (ImGui::BeginTable("RegTable", 7, ImGuiTableFlags_Borders))
    {
        const char *r_names[7] = {"A (Acc)", "B", "C", "D", "E", "H", "L"};
        int r_vals[7] = {cpu.A, cpu.B, cpu.C, cpu.D, cpu.E, cpu.H, cpu.L};
        for (int i = 0; i < 7; i++) ImGui::TableSetupColumn(r_names[i]);
        ImGui::TableHeadersRow();
        ImGui::TableNextRow();
        for (int i = 0; i < 7; i++)
        {
            ImGui::TableSetColumnIndex(i);
            ImGui::Text("%02XH", r_vals[i]);
        }
        ImGui::EndTable();
    }

    ImGui::Spacing();

    // 2. Flags
    ImGui::TextColored(COLOR_GOLD, "CPU STATUS FLAGS");
    if (ImGui::BeginTable("FlagTable", 5, ImGuiTableFlags_Borders))
    {
        const char *f_names[5] = {"Sign (S)", "Zero (Z)", "Aux Carry (AC)", "Parity (P)", "Carry (CY)"};
        int f_vals[5] = {cpu.S, cpu.Z, cpu.AC, cpu.P, cpu.CY};
        for (int i = 0; i < 5; i++) ImGui::TableSetupColumn(f_names[i]);
        ImGui::TableHeadersRow();
        ImGui::TableNextRow();
        for (int i = 0; i < 5; i++)
        {
            ImGui::TableSetColumnIndex(i);
            ImGui::TextColored(f_vals[i] ? COLOR_GREEN : COLOR_MUTED, "%d", f_vals[i]);
        }
        ImGui::EndTable();
    }

    ImGui::Spacing();

    // 3. Loaded Simulator Code Viewer (highlights the next line to execute)
    ImGui::BeginChild("SimCodeView", ImVec2(0, 150), true);
    ImGui::TextColored(COLOR_GOLD, "SIMULATOR CODE (Loaded Program)");
    const vector<string> &lines = app.sim.get_loaded_code();
    int next_idx = app.sim.get_executed_count();
    if (lines.empty())
    {
        ImGui::TextDisabled("No code loaded yet. Write 8085 code on the left and click 'Load into Queue'.");
    }
    else
    {
        for (int i = 0; i < static_cast<int>(lines.size()); i++)
        {
            if (i == next_idx)
                ImGui::TextColored(COLOR_GOLD, ">> %2d: %s   <-- NEXT", i + 1, lines[static_cast<size_t>(i)].c_str());
            else if (i < next_idx)
                ImGui::TextColored(COLOR_GREEN, "   %2d: %s   (done)", i + 1, lines[static_cast<size_t>(i)].c_str());
            else
                ImGui::Text("   %2d: %s", i + 1, lines[static_cast<size_t>(i)].c_str());
        }
    }
    ImGui::EndChild();

    ImGui::Spacing();

    // 4. Queue (FIFO) & Undo/Redo Stacks (LIFO) side by side
    float q_w = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;
    ImGui::BeginChild("QueueView", ImVec2(q_w, 0), true);
    ImGui::TextColored(COLOR_BLUE, "EXECUTION QUEUE (FIFO: %d)", app.sim.get_queue_size());
    queue<string> q_copy = app.sim.get_queue_copy();
    int q_idx = 1;
    while (!q_copy.empty())
    {
        ImGui::BulletText("%d. %s", q_idx++, q_copy.front().c_str());
        q_copy.pop();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("StackView", ImVec2(0, 0), true);
    ImGui::TextColored(COLOR_GOLD, "UNDO STACK: %d  |  REDO STACK: %d",
                       app.sim.get_history_size(), app.sim.get_redo_size());
    stack<CPU> s_copy = app.sim.get_history_copy();
    while (!s_copy.empty())
    {
        CPU snap = s_copy.top();
        ImGui::BulletText("Before [%s] -> A=%02XH, B=%02XH", snap.last_cmd.c_str(), snap.A, snap.B);
        s_copy.pop();
    }
    ImGui::EndChild();

    ImGui::EndChild();
}

// =========================================================
// TAB 3: INTERACTIVE KNOWLEDGE QUIZ
// =========================================================
void draw_quiz_tab(AppState &app)
{
    ImGui::BeginChild("QuizPane", ImVec2(0, 0), true);

    ImGui::TextColored(COLOR_GOLD, "8085 KNOWLEDGE QUIZ  (Bank: %d Loaded)",
                       static_cast<int>(app.quiz_bank.size()));
    ImGui::SameLine(ImGui::GetWindowWidth() - 440.0f);

    const char *len_labels[3] = {"5 Questions", "10 Questions", "20 Questions"};
    const int len_vals[3] = {5, 10, 20};
    ImGui::SetNextItemWidth(160);
    if (ImGui::Combo("##qlen", &app.quiz_len_idx, len_labels, 3))
    {
        app.quiz_length = len_vals[app.quiz_len_idx];
        app.active_quiz = start_random_quiz(app.quiz_bank, app.quiz_length);
        app.quiz_answers.assign(app.active_quiz.size(), -1);
        app.quiz_submitted = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("New Random Set"))
    {
        app.active_quiz = start_random_quiz(app.quiz_bank, app.quiz_length);
        app.quiz_answers.assign(app.active_quiz.size(), -1);
        app.quiz_submitted = false;
    }
    ImGui::Separator();
    ImGui::Spacing();

    if (app.active_quiz.empty())
    {
        ImGui::TextColored(COLOR_RED, "Could not load question.txt or answer.txt.");
        ImGui::EndChild();
        return;
    }

    ImGui::BeginChild("QuizScroll", ImVec2(0, -56), false);
    const char *letters[4] = {"A", "B", "C", "D"};
    for (size_t i = 0; i < app.active_quiz.size(); i++)
    {
        const QuizItem &item = app.active_quiz[i];
        ImGui::TextColored(COLOR_GOLD, "Q%d (Bank #%d): %s",
                           static_cast<int>(i) + 1, item.number, item.question.c_str());

        for (int j = 0; j < 4; j++)
        {
            ImGui::PushID(static_cast<int>(i) * 10 + j);
            string label = string(letters[j]) + ") " + item.options[j];
            ImGui::RadioButton(label.c_str(), &app.quiz_answers[i], j);
            ImGui::PopID();
        }

        if (app.quiz_submitted)
        {
            if (app.quiz_answers[i] == item.correct_index)
                ImGui::TextColored(COLOR_GREEN, "[Correct] %s", item.explanation.c_str());
            else
                ImGui::TextColored(COLOR_RED, "[Incorrect - Answer: %c] %s",
                                   item.correct_letter, item.explanation.c_str());
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
    }
    ImGui::EndChild();

    if (ImGui::Button("Submit Quiz & Save Score", ImVec2(280, 40)))
    {
        app.quiz_score = 0;
        for (size_t i = 0; i < app.active_quiz.size(); i++)
        {
            if (app.quiz_answers[i] == app.active_quiz[i].correct_index)
                app.quiz_score++;
        }
        app.quiz_submitted = true;
        string score_str = to_string(app.quiz_score) + "/" + to_string(app.active_quiz.size());
        log_milestone(DB_FILE, app.student.get_id(), "QUIZ",
                      "Completed 8085 Quiz (" + to_string(app.active_quiz.size()) + " Qs)", score_str);
    }

    if (app.quiz_submitted)
    {
        ImGui::SameLine();
        ImGui::TextColored(COLOR_GREEN, "Final Score: %d / %d (Saved to SQLite3!)",
                           app.quiz_score, static_cast<int>(app.active_quiz.size()));
    }
    ImGui::EndChild();
}

// =========================================================
// TAB 4: STUDENT MILESTONES & STREAK
// =========================================================
void draw_milestones_tab(AppState &app)
{
    ImGui::BeginChild("MilestonePane", ImVec2(0, 0), true);
    ImGui::Text("Student: %s   |   Member Since: %s   |   Daily Streak: %d day(s)",
                app.student.get_username().c_str(),
                app.student.get_created_at().c_str(),
                app.student.get_streak());
    ImGui::Separator();
    ImGui::Spacing();

    vector<MilestoneRow> rows = fetch_student_milestones(DB_FILE, app.student.get_id());
    if (ImGui::BeginTable("MilestoneTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY))
    {
        ImGui::TableSetupColumn("Timestamp", ImGuiTableColumnFlags_WidthFixed, 210);
        ImGui::TableSetupColumn("Activity Type", ImGuiTableColumnFlags_WidthFixed, 150);
        ImGui::TableSetupColumn("Details", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Score", ImGuiTableColumnFlags_WidthFixed, 90);
        ImGui::TableHeadersRow();

        for (const auto &r : rows)
        {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0); ImGui::Text("%s", r.timestamp.c_str());
            ImGui::TableSetColumnIndex(1); ImGui::TextColored(COLOR_GOLD, "%s", r.activity_type.c_str());
            ImGui::TableSetColumnIndex(2); ImGui::Text("%s", r.details.c_str());
            ImGui::TableSetColumnIndex(3); ImGui::Text("%s", r.score.c_str());
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}

// =========================================================
// MAIN ENTRY POINT
// =========================================================
int main()
{
    // 1. Load database, instructions, and quiz bank
    AppState app;
    init_app_data(app);

    // 2. Create desktop window (GLFW + OpenGL 3)
    if (!glfwInit())
        return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);

    GLFWwindow *window = glfwCreateWindow(1360, 820, "8085 Instruction Learning Simulator", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    // 3. Initialize Dear ImGui with theme & larger font
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    apply_theme(io);
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    // 4. Main GUI Loop
    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("MainHost", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);

        if (!app.logged_in)
        {
            draw_login_screen(app, io.DisplaySize);
        }
        else
        {
            draw_top_bar(app);
            if (ImGui::BeginTabBar("MainTabs"))
            {
                if (ImGui::BeginTabItem("Instruction Library (DLL & CRUD)")) { draw_library_tab(app); ImGui::EndTabItem(); }
                if (ImGui::BeginTabItem("Execution Simulator (Queue & Stack)")) { draw_simulator_tab(app); ImGui::EndTabItem(); }
                if (ImGui::BeginTabItem("Knowledge Quiz")) { draw_quiz_tab(app); ImGui::EndTabItem(); }
                if (ImGui::BeginTabItem("Milestones & Streak")) { draw_milestones_tab(app); ImGui::EndTabItem(); }
                ImGui::EndTabBar();
            }
        }

        ImGui::End();

        ImGui::Render();
        int display_w = 0, display_h = 0;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.07f, 0.09f, 0.15f, 1.00f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    // 5. Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
