#ifndef USER_HPP
#define USER_HPP

#include <ctime>
#include <functional>
#include <iomanip>
#include <iostream>
#include <sqlite3.h>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

// Represents a logged-in student account
class Student
{
private:
    int id = -1;
    string username;
    int streak = 0;
    string last_active_date;
    string created_at;

public:
    Student() = default;

    Student(int uid, string uname, int st, string last_date, string created)
        : id(uid), username(uname), streak(st),
          last_active_date(last_date), created_at(created) {}

    // Getters
    int get_id() const { return id; }
    string get_username() const { return username; }
    int get_streak() const { return streak; }
    string get_last_active_date() const { return last_active_date; }
    string get_created_at() const { return created_at; }

    // Setters
    void set_streak(int s) { streak = s; }
    void set_last_active_date(const string &d) { last_active_date = d; }
};

// One row from the milestones history table
struct MilestoneRow
{
    string timestamp;
    string activity_type;
    string details;
    string score;
};

// Helper: safely read a text column from an SQLite row
inline string user_col_text(sqlite3_stmt *stmt, int col)
{
    const unsigned char *txt = sqlite3_column_text(stmt, col);
    return txt ? reinterpret_cast<const char *>(txt) : "";
}

// Current timestamp: "YYYY-MM-DD HH:MM:SS"
inline string get_current_timestamp()
{
    time_t now = time(nullptr);
    tm *ltm = localtime(&now);
    stringstream ss;
    ss << put_time(ltm, "%Y-%m-%d %H:%M:%S");
    return ss.str();
}

// Date string with day offset (0 = today, -1 = yesterday): "YYYY-MM-DD"
inline string get_date_offset(int days_offset = 0)
{
    time_t target = time(nullptr) + (days_offset * 86400);
    tm *ltm = localtime(&target);
    stringstream ss;
    ss << put_time(ltm, "%Y-%m-%d");
    return ss.str();
}

// Simple salted hash for student passwords
inline string hash_password(const string &pw)
{
    return to_string(hash<string>{}(pw + "_8085_salt"));
}

// Create students and milestones tables if they do not exist
inline bool init_user_tables(const string &db_name)
{
    sqlite3 *db = nullptr;
    if (sqlite3_open(db_name.c_str(), &db) != SQLITE_OK)
        return false;

    const char *sql =
        "CREATE TABLE IF NOT EXISTS students ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "username TEXT UNIQUE NOT NULL,"
        "password_hash TEXT NOT NULL,"
        "created_at TEXT NOT NULL,"
        "last_active_date TEXT NOT NULL,"
        "streak INTEGER DEFAULT 1"
        ");"
        "CREATE TABLE IF NOT EXISTS milestones ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "student_id INTEGER NOT NULL,"
        "activity_type TEXT NOT NULL,"
        "details TEXT,"
        "score TEXT,"
        "timestamp TEXT NOT NULL,"
        "FOREIGN KEY(student_id) REFERENCES students(id)"
        ");";

    char *err = nullptr;
    bool ok = (sqlite3_exec(db, sql, nullptr, nullptr, &err) == SQLITE_OK);
    if (!ok)
    {
        cerr << "[SQLite User Table Error] " << err << endl;
        sqlite3_free(err);
    }

    sqlite3_close(db);
    return ok;
}

// Save a timestamped activity or quiz milestone for the student
inline void log_milestone(const string &db_name, int student_id,
                          const string &activity_type, const string &details,
                          const string &score = "-")
{
    if (student_id <= 0)
        return;

    sqlite3 *db = nullptr;
    if (sqlite3_open(db_name.c_str(), &db) != SQLITE_OK)
        return;

    const char *sql =
        "INSERT INTO milestones (student_id, activity_type, details, score, timestamp) "
        "VALUES (?, ?, ?, ?, ?);";

    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK)
    {
        string ts = get_current_timestamp();
        sqlite3_bind_int(stmt, 1, student_id);
        sqlite3_bind_text(stmt, 2, activity_type.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, details.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, score.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 5, ts.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
    }

    sqlite3_finalize(stmt);
    sqlite3_close(db);
}

// Update daily streak based on last active date
inline void refresh_student_streak(const string &db_name, Student &student)
{
    string today = get_date_offset(0);
    string yesterday = get_date_offset(-1);
    string last = student.get_last_active_date();

    if (last == today)
        return; // Already active today

    int new_streak = (last == yesterday) ? (student.get_streak() + 1) : 1;

    sqlite3 *db = nullptr;
    if (sqlite3_open(db_name.c_str(), &db) != SQLITE_OK)
        return;

    const char *sql = "UPDATE students SET streak = ?, last_active_date = ? WHERE id = ?;";
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK)
    {
        sqlite3_bind_int(stmt, 1, new_streak);
        sqlite3_bind_text(stmt, 2, today.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 3, student.get_id());
        if (sqlite3_step(stmt) == SQLITE_DONE)
        {
            student.set_streak(new_streak);
            student.set_last_active_date(today);
        }
    }

    sqlite3_finalize(stmt);
    sqlite3_close(db);
}

// Create a new student account
inline bool signup_student(const string &db_name, const string &username,
                           const string &password, Student &out_student)
{
    if (username.empty() || password.empty())
        return false;

    sqlite3 *db = nullptr;
    if (sqlite3_open(db_name.c_str(), &db) != SQLITE_OK)
        return false;

    string created_ts = get_current_timestamp();
    string today = get_date_offset(0);
    string pw_hash = hash_password(password);

    const char *sql =
        "INSERT INTO students (username, password_hash, created_at, last_active_date, streak) "
        "VALUES (?, ?, ?, ?, 1);";

    sqlite3_stmt *stmt = nullptr;
    bool ok = false;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK)
    {
        sqlite3_bind_text(stmt, 1, username.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, pw_hash.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, created_ts.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, today.c_str(), -1, SQLITE_TRANSIENT);

        if (sqlite3_step(stmt) == SQLITE_DONE)
        {
            int new_id = static_cast<int>(sqlite3_last_insert_rowid(db));
            out_student = Student(new_id, username, 1, today, created_ts);
            ok = true;
        }
    }

    sqlite3_finalize(stmt);
    sqlite3_close(db);

    if (ok)
        log_milestone(db_name, out_student.get_id(), "SIGN_UP", "Created student account");
    return ok;
}

// Log in an existing student account
inline bool login_student(const string &db_name, const string &username,
                          const string &password, Student &out_student)
{
    sqlite3 *db = nullptr;
    if (sqlite3_open(db_name.c_str(), &db) != SQLITE_OK)
        return false;

    string pw_hash = hash_password(password);
    const char *sql =
        "SELECT id, username, streak, last_active_date, created_at "
        "FROM students WHERE username = ? AND password_hash = ?;";

    sqlite3_stmt *stmt = nullptr;
    bool found = false;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK)
    {
        sqlite3_bind_text(stmt, 1, username.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, pw_hash.c_str(), -1, SQLITE_TRANSIENT);

        if (sqlite3_step(stmt) == SQLITE_ROW)
        {
            out_student = Student(
                sqlite3_column_int(stmt, 0),
                user_col_text(stmt, 1),
                sqlite3_column_int(stmt, 2),
                user_col_text(stmt, 3),
                user_col_text(stmt, 4));
            found = true;
        }
    }

    sqlite3_finalize(stmt);
    sqlite3_close(db);

    if (found)
    {
        refresh_student_streak(db_name, out_student);
        log_milestone(db_name, out_student.get_id(), "LOGIN", "Logged into simulator");
    }
    return found;
}

// Fetch the latest 25 milestones for the GUI table
inline vector<MilestoneRow> fetch_student_milestones(const string &db_name, int student_id)
{
    vector<MilestoneRow> rows;
    sqlite3 *db = nullptr;
    if (sqlite3_open(db_name.c_str(), &db) != SQLITE_OK)
        return rows;

    const char *sql =
        "SELECT timestamp, activity_type, details, score "
        "FROM milestones WHERE student_id = ? ORDER BY id DESC LIMIT 25;";

    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK)
    {
        sqlite3_bind_int(stmt, 1, student_id);
        while (sqlite3_step(stmt) == SQLITE_ROW)
        {
            rows.push_back({
                user_col_text(stmt, 0),
                user_col_text(stmt, 1),
                user_col_text(stmt, 2),
                user_col_text(stmt, 3)
            });
        }
    }

    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return rows;
}

// Console display helper for student milestones
inline void show_student_milestones(const string &db_name, const Student &student)
{
    cout << "\n==========================================" << endl;
    cout << "       STUDENT PROFILE & MILESTONES       " << endl;
    cout << "==========================================" << endl;
    cout << "  Student       : " << student.get_username() << " (ID #" << student.get_id() << ")" << endl;
    cout << "  Member Since  : " << student.get_created_at() << endl;
    cout << "  Daily Streak  : " << student.get_streak() << " day(s)" << endl;
    cout << "  Last Active   : " << student.get_last_active_date() << endl;
    cout << "------------------------------------------" << endl;

    vector<MilestoneRow> rows = fetch_student_milestones(db_name, student.get_id());
    if (rows.empty())
    {
        cout << "  No milestones recorded yet." << endl;
    }
    else
    {
        for (const auto &r : rows)
        {
            cout << "  [" << r.timestamp << "] " << left << setw(10) << r.activity_type << " | " << r.details;
            if (r.score != "-")
                cout << " (Score: " << r.score << ")";
            cout << endl;
        }
    }
    cout << "==========================================" << endl;
}

#endif
