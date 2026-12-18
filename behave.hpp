#ifndef BEHAVE_HPP
#define BEHAVE_HPP

#include "class.hpp"
#include <cctype>
#include <iostream>
#include <queue>
#include <sstream>
#include <stack>
#include <string>
#include <vector>

using namespace std;

// Stores the 8085 CPU registers and status flags
struct CPU
{
    int A = 0, B = 0, C = 0, D = 0, E = 0, H = 0, L = 0;
    int S = 0, Z = 0, AC = 0, P = 0, CY = 0;
    string last_cmd = "START";
};

// Simulates 8085 instructions using a Queue (execution) and two Stacks (Undo / Redo)
class Simulator
{
private:
    CPU cpu;
    queue<string> q;            // FIFO Queue: instructions waiting to run
    stack<CPU> history;         // LIFO Stack: previous CPU states for Undo
    stack<CPU> redo_stack;      // LIFO Stack: undone CPU states for Redo
    vector<string> loaded_code; // All loaded lines (for showing code in GUI)
    int executed_count = 0;     // Index of the next instruction in loaded_code
    string last_error;          // Most recent syntax or runtime error

    // Return pointer to register A..L, or nullptr if invalid
    int *get_reg(const string &r)
    {
        if (r == "A") return &cpu.A;
        if (r == "B") return &cpu.B;
        if (r == "C") return &cpu.C;
        if (r == "D") return &cpu.D;
        if (r == "E") return &cpu.E;
        if (r == "H") return &cpu.H;
        if (r == "L") return &cpu.L;
        return nullptr;
    }

    bool is_valid_reg(const string &r) const
    {
        return r == "A" || r == "B" || r == "C" || r == "D" ||
               r == "E" || r == "H" || r == "L";
    }

    // Safely convert a hex string like "25H" or "0A" into an 8-bit integer (0..255)
    bool parse_hex_safe(const string &raw, int &out_val) const
    {
        string val = to_upper(trim(raw));
        if (!val.empty() && val.back() == 'H')
            val.pop_back();

        if (val.empty() || val.size() > 2)
            return false;

        for (char c : val)
        {
            if (!isxdigit(static_cast<unsigned char>(c)))
                return false;
        }

        out_val = stoi(val, nullptr, 16);
        return true;
    }

    // Split a command like "MVI A, 25H" into op="MVI", arg1="A", arg2="25H"
    void split_instruction(const string &cmd, string &op, string &arg1,
                           string &arg2, bool &has_comma) const
    {
        op.clear();
        arg1.clear();
        arg2.clear();
        has_comma = false;

        size_t space = cmd.find(' ');
        if (space == string::npos)
        {
            op = cmd;
            return;
        }

        op = cmd.substr(0, space);
        string rest = trim(cmd.substr(space + 1));
        size_t comma = rest.find(',');

        if (comma == string::npos)
        {
            arg1 = rest;
        }
        else
        {
            has_comma = true;
            arg1 = trim(rest.substr(0, comma));
            arg2 = trim(rest.substr(comma + 1));
        }
    }

    // Update Zero (Z), Sign (S), and Parity (P) flags after an 8-bit result
    void update_flags(int result)
    {
        cpu.Z = (result == 0) ? 1 : 0;
        cpu.S = (result >= 128) ? 1 : 0;

        int ones = 0;
        for (int i = 0; i < 8; i++)
        {
            if ((result >> i) & 1)
                ones++;
        }
        cpu.P = (ones % 2 == 0) ? 1 : 0;
    }

    void clear_redo()
    {
        while (!redo_stack.empty())
            redo_stack.pop();
    }

public:
    // Check one instruction line for syntax errors.
    // Returns "" if valid, or a clear error message if invalid.
    string validate_line(const string &raw_line) const
    {
        string cmd = to_upper(trim(raw_line));
        if (cmd.empty())
            return "";

        string op, arg1, arg2;
        bool has_comma = false;
        split_instruction(cmd, op, arg1, arg2, has_comma);

        // 2-operand instructions: MVI <reg>, <hex> and MOV <dst>, <src>
        if (op == "MVI")
        {
            if (!has_comma)
                return "Missing comma ','. Expected format: MVI A, 15H";
            if (!is_valid_reg(arg1))
                return "Invalid register '" + arg1 + "'. Use A, B, C, D, E, H, or L.";
            int dummy = 0;
            if (!parse_hex_safe(arg2, dummy))
                return "Invalid 8-bit hex value '" + arg2 + "'. Example: 15H";
            return "";
        }
        if (op == "MOV")
        {
            if (!has_comma)
                return "Missing comma ','. Expected format: MOV B, A";
            if (!is_valid_reg(arg1) || !is_valid_reg(arg2))
                return "Invalid register in MOV. Use A, B, C, D, E, H, or L.";
            return "";
        }

        // 1-register instructions: ADD, SUB, INR, DCR
        if (op == "ADD" || op == "SUB" || op == "INR" || op == "DCR")
        {
            if (has_comma || !is_valid_reg(arg1))
                return "Expected one register (A-L). Example: " + op + " B";
            return "";
        }

        // 1-hex instruction: ADI <hex>
        if (op == "ADI")
        {
            int dummy = 0;
            if (has_comma || !parse_hex_safe(arg1, dummy))
                return "Invalid 8-bit hex value '" + arg1 + "'. Example: ADI 10H";
            return "";
        }

        // 0-operand instruction: HLT
        if (op == "HLT")
        {
            if (!arg1.empty())
                return "HLT does not take any operands.";
            return "";
        }

        return "Unknown instruction '" + op + "'. Supported: MVI, MOV, ADD, ADI, SUB, INR, DCR, HLT.";
    }

    // Validate and load a multi-line 8085 program into the FIFO queue.
    // Returns false and fills error_msg if any line has a syntax error.
    bool load_program(const string &program_text, string &error_msg, int &loaded_count)
    {
        reset();
        error_msg.clear();
        loaded_count = 0;

        stringstream ss(program_text);
        string line;
        int line_num = 0;
        vector<string> valid_lines;

        while (getline(ss, line))
        {
            line_num++;
            string clean = to_upper(trim(line));
            if (clean.empty())
                continue;

            string err = validate_line(clean);
            if (!err.empty())
            {
                error_msg = "Syntax Error on line " + to_string(line_num) +
                            " (\"" + clean + "\"): " + err;
                last_error = error_msg;
                return false;
            }
            valid_lines.push_back(clean);
        }

        for (const string &cmd : valid_lines)
        {
            q.push(cmd);
            loaded_code.push_back(cmd);
        }
        loaded_count = static_cast<int>(valid_lines.size());
        return true;
    }

    // Push a single instruction into the queue
    void add_instruction(string line)
    {
        line = to_upper(trim(line));
        if (!line.empty())
        {
            q.push(line);
            loaded_code.push_back(line);
        }
    }

    // Pop and execute the next instruction from the FIFO queue
    bool step_next()
    {
        last_error.clear();

        // If the user just clicked Undo, stepping forward replays the undone step
        if (!redo_stack.empty())
            return redo();

        if (q.empty())
        {
            last_error = "Queue is empty! Load instructions to run.";
            return false;
        }

        string cmd = q.front();
        string err = validate_line(cmd);
        if (!err.empty())
        {
            last_error = "Syntax Error (\"" + cmd + "\"): " + err;
            return false;
        }

        q.pop();            // FIFO pop
        history.push(cpu);  // Save snapshot for Undo
        clear_redo();       // New step clears Redo history
        cpu.last_cmd = cmd;

        string op, arg1, arg2;
        bool has_comma = false;
        split_instruction(cmd, op, arg1, arg2, has_comma);

        int hex_val = 0;
        if (op == "MVI")
        {
            parse_hex_safe(arg2, hex_val);
            *get_reg(arg1) = hex_val & 0xFF;
        }
        else if (op == "MOV")
        {
            *get_reg(arg1) = *get_reg(arg2);
        }
        else if (op == "ADD")
        {
            int sum = cpu.A + *get_reg(arg1);
            cpu.CY = (sum > 0xFF) ? 1 : 0;
            cpu.A = sum & 0xFF;
            update_flags(cpu.A);
        }
        else if (op == "ADI")
        {
            parse_hex_safe(arg1, hex_val);
            int sum = cpu.A + hex_val;
            cpu.CY = (sum > 0xFF) ? 1 : 0;
            cpu.A = sum & 0xFF;
            update_flags(cpu.A);
        }
        else if (op == "SUB")
        {
            int diff = cpu.A - *get_reg(arg1);
            cpu.CY = (diff < 0) ? 1 : 0;
            cpu.A = diff & 0xFF;
            update_flags(cpu.A);
        }
        else if (op == "INR")
        {
            int *reg = get_reg(arg1);
            *reg = (*reg + 1) & 0xFF;
            update_flags(*reg);
        }
        else if (op == "DCR")
        {
            int *reg = get_reg(arg1);
            *reg = (*reg - 1) & 0xFF;
            update_flags(*reg);
        }
        else if (op == "HLT")
        {
            while (!q.empty())
                q.pop();
        }

        executed_count++;
        return true;
    }

    // Undo the last executed step using the Undo Stack
    bool undo()
    {
        last_error.clear();
        if (history.empty())
        {
            last_error = "Nothing to undo.";
            return false;
        }

        redo_stack.push(cpu); // Save current state for Redo
        cpu = history.top();
        history.pop();
        if (executed_count > 0)
            executed_count--;
        return true;
    }

    // Redo the last undone step using the Redo Stack
    bool redo()
    {
        last_error.clear();
        if (redo_stack.empty())
        {
            last_error = "Nothing to redo.";
            return false;
        }

        history.push(cpu); // Save current state back to Undo Stack
        cpu = redo_stack.top();
        redo_stack.pop();
        executed_count++;
        return true;
    }

    // Reset CPU, Queue, Stacks, and loaded code
    void reset()
    {
        cpu = CPU();
        while (!q.empty()) q.pop();
        while (!history.empty()) history.pop();
        clear_redo();
        loaded_code.clear();
        executed_count = 0;
        last_error.clear();
    }

    void show_cpu() const
    {
        cout << hex << uppercase
             << "  Registers -> A:" << cpu.A << "  B:" << cpu.B << "  C:" << cpu.C
             << "  D:" << cpu.D << "  E:" << cpu.E << "  H:" << cpu.H << "  L:" << cpu.L << endl
             << dec
             << "  Flags     -> S:" << cpu.S << "  Z:" << cpu.Z << "  AC:" << cpu.AC
             << "  P:" << cpu.P << "  CY:" << cpu.CY << endl;
    }

    // Simple getters for the GUI
    const CPU &get_cpu() const { return cpu; }
    int get_queue_size() const { return static_cast<int>(q.size()); }
    int get_history_size() const { return static_cast<int>(history.size()); }
    int get_redo_size() const { return static_cast<int>(redo_stack.size()); }
    int get_executed_count() const { return executed_count; }
    const string &get_last_error() const { return last_error; }
    const vector<string> &get_loaded_code() const { return loaded_code; }
    queue<string> get_queue_copy() const { return q; }
    stack<CPU> get_history_copy() const { return history; }
    stack<CPU> get_redo_copy() const { return redo_stack; }
};

#endif
