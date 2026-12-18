#ifndef CLASS_HPP
#define CLASS_HPP

#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace std;

// Remove leading and trailing spaces/newlines
inline string trim(const string &str)
{
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == string::npos)
        return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, last - first + 1);
}

// Convert a string to UPPERCASE
inline string to_upper(string s)
{
    for (char &c : s)
        c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

// One node in the Doubly Linked List (represents one 8085 instruction)
class ins
{
private:
    string mnemonic;
    string syntax;
    string bytes = "1";
    string description;
    string action;
    string flags = "None";
    string example;
    ins *next = nullptr;
    ins *prev = nullptr;

public:
    // Constructor 1: Default
    ins() = default;

    // Constructor 2: Quick 3-parameter creation
    ins(string m, string desc, string ex)
        : mnemonic(m), syntax(m), description(desc), example(ex) {}

    // Constructor 3: Full 7-parameter creation
    ins(string m, string syn, string b, string desc, string act, string flg, string ex)
        : mnemonic(m), syntax(syn), bytes(b), description(desc),
          action(act), flags(flg), example(ex) {}

    // Getters
    string get_mnemonic() const { return mnemonic; }
    string get_syntax() const { return syntax; }
    string get_bytes() const { return bytes; }
    string get_description() const { return description; }
    string get_action() const { return action; }
    string get_flags() const { return flags; }
    string get_example() const { return example; }
    ins *get_next() const { return next; }
    ins *get_prev() const { return prev; }

    // Setters
    void set_mnemonic(const string &m) { mnemonic = m; }
    void set_syntax(const string &s) { syntax = s; }
    void set_bytes(const string &b) { bytes = b; }
    void set_description(const string &d) { description = d; }
    void set_action(const string &a) { action = a; }
    void set_flags(const string &f) { flags = f; }
    void set_example(const string &e) { example = e; }
    void set_next(ins *n) { next = n; }
    void set_prev(ins *p) { prev = p; }

    void print() const
    {
        cout << "  [" << syntax << "]  (Bytes: " << bytes << " | Flags: " << flags << ")" << endl;
        cout << "     Meaning : " << description << endl;
        if (!action.empty())
            cout << "     Action  : " << action << endl;
        if (!example.empty())
            cout << "     Example : " << example << endl;
    }
};

// Doubly Linked List storing a category of 8085 instructions (supports CRUD)
class ins_list
{
private:
    ins *head = nullptr;
    ins *tail = nullptr;
    int size = 0;

public:
    ins_list() = default;

    ~ins_list()
    {
        ins *curr = head;
        while (curr != nullptr)
        {
            ins *next_node = curr->get_next();
            delete curr;
            curr = next_node;
        }
    }

    int get_size() const { return size; }
    ins *get_head() const { return head; }
    ins *get_tail() const { return tail; }

    // CREATE: Append an existing node to the end of the list
    void add_tail(ins *new_ins)
    {
        if (size == 0)
        {
            head = tail = new_ins;
        }
        else
        {
            tail->set_next(new_ins);
            new_ins->set_prev(tail);
            tail = new_ins;
        }
        size++;
    }

    // CREATE: Construct a node from strings and append it
    void add_tail(string mnemonic, string desc, string example)
    {
        add_tail(new ins(mnemonic, desc, example));
    }

    // READ: Find an instruction by mnemonic or syntax
    ins *search_ins(const string &target) const
    {
        string q = to_upper(trim(target));
        for (ins *curr = head; curr != nullptr; curr = curr->get_next())
        {
            if (to_upper(curr->get_mnemonic()) == q || to_upper(curr->get_syntax()) == q)
                return curr;
        }
        return nullptr;
    }

    // READ: Find an instruction by 0-based index
    ins *search_ins(int index) const
    {
        if (index < 0 || index >= size)
            return nullptr;
        ins *curr = head;
        for (int i = 0; i < index; i++)
            curr = curr->get_next();
        return curr;
    }

    // UPDATE: Change an existing instruction's description, flags, or example
    bool update_ins(const string &target, const string &new_desc,
                    const string &new_flags, const string &new_ex)
    {
        ins *found = search_ins(target);
        if (found == nullptr)
            return false;

        if (!new_desc.empty()) found->set_description(new_desc);
        if (!new_flags.empty()) found->set_flags(new_flags);
        if (!new_ex.empty()) found->set_example(new_ex);
        return true;
    }

    // DELETE: Remove a node from the Doubly Linked List and free its memory
    bool delete_ins(const string &target)
    {
        ins *found = search_ins(target);
        if (found == nullptr)
            return false;

        if (found == head && found == tail)
        {
            head = tail = nullptr;
        }
        else if (found == head)
        {
            head = found->get_next();
            head->set_prev(nullptr);
        }
        else if (found == tail)
        {
            tail = found->get_prev();
            tail->set_next(nullptr);
        }
        else
        {
            found->get_prev()->set_next(found->get_next());
            found->get_next()->set_prev(found->get_prev());
        }

        delete found;
        size--;
        return true;
    }

    int print_matches(const string &target) const
    {
        string q = to_upper(trim(target));
        int count = 0;
        for (ins *curr = head; curr != nullptr; curr = curr->get_next())
        {
            if (to_upper(curr->get_mnemonic()) == q || to_upper(curr->get_syntax()) == q)
            {
                curr->print();
                cout << endl;
                count++;
            }
        }
        return count;
    }

    void print_all() const
    {
        if (size == 0)
        {
            cout << "  (No instructions in this category)" << endl;
            return;
        }
        int idx = 1;
        for (ins *curr = head; curr != nullptr; curr = curr->get_next())
        {
            cout << idx++ << ".";
            curr->print();
            cout << endl;
        }
    }
};

// FILE I/O: Save all 5 lists to a pipe-delimited text file
inline bool save_instructions_to_file(const string &filename, ins_list lists[5])
{
    ofstream out(filename);
    if (!out.is_open())
        return false;

    for (int cat = 0; cat < 5; cat++)
    {
        for (ins *curr = lists[cat].get_head(); curr != nullptr; curr = curr->get_next())
        {
            out << cat << "|" << curr->get_mnemonic() << "|" << curr->get_syntax() << "|"
                << curr->get_bytes() << "|" << curr->get_description() << "|"
                << curr->get_action() << "|" << curr->get_flags() << "|"
                << curr->get_example() << "\n";
        }
    }
    return true;
}

// FILE I/O: Load all 5 lists from a pipe-delimited text file
inline bool load_saved_instructions(const string &filename, ins_list lists[5])
{
    ifstream in(filename);
    if (!in.is_open())
        return false;

    string line;
    while (getline(in, line))
    {
        if (trim(line).empty())
            continue;

        stringstream ss(line);
        string cat_str, mnem, syn, bytes, desc, act, flg, ex;
        getline(ss, cat_str, '|');
        getline(ss, mnem, '|');
        getline(ss, syn, '|');
        getline(ss, bytes, '|');
        getline(ss, desc, '|');
        getline(ss, act, '|');
        getline(ss, flg, '|');
        getline(ss, ex, '|');

        int cat = stoi(cat_str);
        if (cat >= 0 && cat < 5)
            lists[cat].add_tail(new ins(mnem, syn, bytes, desc, act, flg, ex));
    }
    return true;
}

// FILE I/O: Seed initial instructions from instruction.txt
inline bool load_from_reference_txt(const string &filename, ins_list lists[5])
{
    ifstream file(filename);
    if (!file.is_open())
        return false;

    const char *headers[5] = {
        "DATA TRANSFER INSTRUCTIONS", "ARITHMETIC INSTRUCTIONS",
        "LOGICAL INSTRUCTIONS", "BRANCH INSTRUCTIONS", "CONTROL INSTRUCTIONS"
    };

    string line;
    int current_cat = -1;
    ins *current_ins = nullptr;

    while (getline(file, line))
    {
        string t = trim(line);
        if (t.empty() || t[0] == '=' || t[0] == '-')
            continue;

        // Check if this line starts a new category section
        bool switched = false;
        for (int i = 0; i < 5; i++)
        {
            if (t.find(headers[i]) != string::npos)
            {
                current_cat = i;
                current_ins = nullptr;
                switched = true;
                break;
            }
        }
        if (switched || current_cat == -1)
            continue;

        // Indented lines belong to the current instruction's details
        if (current_ins != nullptr && (line[0] == ' ' || line[0] == '\t'))
        {
            if (t.find("Meaning :") == 0)      current_ins->set_description(trim(t.substr(9)));
            else if (t.find("Action  :") == 0) current_ins->set_action(trim(t.substr(9)));
            else if (t.find("Flags   :") == 0) current_ins->set_flags(trim(t.substr(9)));
            else if (t.find("Example :") == 0) current_ins->set_example(trim(t.substr(9)));
            else if (!current_ins->get_description().empty() && t.find(":") == string::npos)
                current_ins->set_description(current_ins->get_description() + " " + t);
            continue;
        }

        // New instruction header line (contains "Opcode:")
        size_t op_pos = t.find("Opcode:");
        if (op_pos != string::npos)
        {
            string syn = trim(t.substr(0, op_pos));
            size_t b_pos = t.find("Bytes:");
            string byte_val = (b_pos != string::npos) ? trim(t.substr(b_pos + 6)) : "1";

            size_t sp_pos = syn.find(' ');
            string mnem = (sp_pos != string::npos) ? syn.substr(0, sp_pos) : syn;
            string default_flags = (current_cat == 0) ? "None" : "Varies";

            current_ins = new ins(mnem, syn, byte_val, "", "", default_flags, "");
            lists[current_cat].add_tail(current_ins);
        }
    }
    return true;
}

#endif
