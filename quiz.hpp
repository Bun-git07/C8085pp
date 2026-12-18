#ifndef QUIZ_HPP
#define QUIZ_HPP

#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

struct QuizItem
{
    int number = 0;
    string question;
    string options[4];
    int correct_index = 0; // 0..3
    char correct_letter = 'A';
    string explanation;
};

inline string q_trim(const string &s)
{
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == string::npos)
        return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

// Loads all 200 questions from question.txt and pairs them with answer.txt
inline vector<QuizItem> load_quiz_bank(const string &q_file, const string &a_file)
{
    struct AnswerMeta
    {
        char letter;
        int index;
        string explanation;
    };

    map<int, AnswerMeta> answers;
    ifstream af(a_file);
    string line;

    // 1. Parse answer.txt: "number | letter | index | correct option | explanation"
    while (getline(af, line))
    {
        string clean = q_trim(line);
        if (clean.empty() || clean[0] == '#')
            continue;

        vector<string> parts;
        stringstream ss(clean);
        string token;
        while (getline(ss, token, '|'))
        {
            parts.push_back(q_trim(token));
        }

        if (parts.size() >= 5)
        {
            int num = stoi(parts[0]);
            char let = parts[1].empty() ? 'A' : parts[1][0];
            int idx = stoi(parts[2]);
            string exp = parts[4];
            answers[num] = {let, idx, exp};
        }
    }

    // 2. Parse question.txt: numbered prompt followed by A), B), C), D)
    vector<QuizItem> bank;
    ifstream qf(q_file);
    QuizItem current;
    bool in_question = false;

    while (getline(qf, line))
    {
        string clean = q_trim(line);
        if (clean.empty())
            continue;

        // Check if line starts with digits followed by '.' (e.g., "1. Which flags...")
        size_t dot_pos = clean.find('.');
        if (dot_pos != string::npos && dot_pos > 0)
        {
            bool all_digits = true;
            for (size_t i = 0; i < dot_pos; i++)
            {
                if (!isdigit(static_cast<unsigned char>(clean[i])))
                {
                    all_digits = false;
                    break;
                }
            }

            if (all_digits)
            {
                if (in_question && answers.count(current.number))
                {
                    bank.push_back(current);
                }
                current = QuizItem();
                current.number = stoi(clean.substr(0, dot_pos));
                current.question = q_trim(clean.substr(dot_pos + 1));

                auto it = answers.find(current.number);
                if (it != answers.end())
                {
                    current.correct_letter = it->second.letter;
                    current.correct_index = it->second.index;
                    current.explanation = it->second.explanation;
                }
                in_question = true;
                continue;
            }
        }

        // Parse options A) .. D)
        if (in_question && clean.size() >= 2 && clean[1] == ')')
        {
            char opt = toupper(static_cast<unsigned char>(clean[0]));
            if (opt >= 'A' && opt <= 'D')
            {
                current.options[opt - 'A'] = q_trim(clean.substr(2));
            }
        }
    }

    if (in_question && answers.count(current.number))
    {
        bank.push_back(current);
    }

    return bank;
}

// Pick N random questions from the loaded bank
inline vector<QuizItem> start_random_quiz(const vector<QuizItem> &bank, int count = 5)
{
    vector<QuizItem> pool = bank;
    static mt19937 rng(random_device{}());
    shuffle(pool.begin(), pool.end(), rng);
    if (static_cast<int>(pool.size()) > count)
    {
        pool.resize(count);
    }
    return pool;
}

#endif