
#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <sstream>
#include <iomanip>
#include <limits>
#include <map>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <ctime>

using namespace std;

struct Expense {
    int id;
    string date;        // YYYY-MM-DD
    string category;
    string description;
    double amount;
};

vector<Expense> expenses;
map<string, double> budgets;

struct SavingsGoal {
    int id;
    string name;
    double target;
    double saved;
    string deadline; // YYYY-MM-DD
};
vector<SavingsGoal> goals;
const string GOAL_FILE = "savings_goals.txt";
int nextGoalId = 1;

struct NoSpendChallenge {
    int id;
    string name;
    string startDate;
    string endDate;
    int durationDays;
    double targetSavings;
    string nonEssentialCats;
    string status;
    string notes;
};
vector<NoSpendChallenge> challenges;
const string CHALLENGE_FILE = "challenges.txt";
int nextChallengeId = 1;

const string EXPENSE_FILE = "expenses.txt";
const string BUDGET_FILE = "budgets.txt";
int nextId = 1;

// ---------- Input helpers ----------

string trim(const string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

string readLine(const string& prompt) {
    string value;
    cout << prompt;
    getline(cin, value);
    return trim(value);
}

int readInt(const string& prompt, int minValue, int maxValue) {
    while (true) {
        string input = readLine(prompt);
        stringstream ss(input);
        int value;
        char extra;

        if (ss >> value && !(ss >> extra) &&
            value >= minValue && value <= maxValue) {
            return value;
        }
        cout << "Invalid input. Enter a number from "
             << minValue << " to " << maxValue << ".\n";
    }
}

double readAmount(const string& prompt, bool allowZero = false) {
    while (true) {
        string input = readLine(prompt);
        stringstream ss(input);
        double amount;
        char extra;

        if (ss >> amount && !(ss >> extra) &&
            isfinite(amount) &&
            (allowZero ? amount >= 0 : amount > 0)) {
            return amount;
        }
        cout << "Invalid amount. Enter a "
             << (allowZero ? "non-negative" : "positive")
             << " number.\n";
    }
}

string cleanField(string value) {
    replace(value.begin(), value.end(), '|', '/');
    return trim(value);
}

// ---------- Date validation ----------

bool isLeapYear(int year) {
    return (year % 400 == 0) ||
           (year % 4 == 0 && year % 100 != 0);
}

bool validDate(const string& date) {
    if (date.size() != 10 || date[4] != '-' || date[7] != '-')
        return false;

    for (int i = 0; i < 10; ++i) {
        if (i == 4 || i == 7) continue;
        if (!isdigit(static_cast<unsigned char>(date[i])))
            return false;
    }

    int year = stoi(date.substr(0, 4));
    int month = stoi(date.substr(5, 2));
    int day = stoi(date.substr(8, 2));

    if (year < 1900 || month < 1 || month > 12)
        return false;

    int daysInMonth[] = {31, 28, 31, 30, 31, 30,
                         31, 31, 30, 31, 30, 31};

    if (month == 2 && isLeapYear(year))
        daysInMonth[1] = 29;

    return day >= 1 && day <= daysInMonth[month - 1];
}

string readDate(const string& prompt) {
    while (true) {
        string date = readLine(prompt);
        if (validDate(date)) return date;
        cout << "Invalid date. Use YYYY-MM-DD, for example 2026-10-12.\n";
    }
}

bool validMonth(const string& month) {
    if (month.size() != 7 || month[4] != '-') return false;

    for (int i = 0; i < 7; ++i) {
        if (i == 4) continue;
        if (!isdigit(static_cast<unsigned char>(month[i])))
            return false;
    }

    int year = stoi(month.substr(0, 4));
    int mon = stoi(month.substr(5, 2));
    return year >= 1900 && mon >= 1 && mon <= 12;
}

string readMonth(const string& prompt) {
    while (true) {
        string month = readLine(prompt);
        if (validMonth(month)) return month;
        cout << "Invalid month. Use YYYY-MM, for example 2026-10.\n";
    }
}

string getMonth(const string& date) {
    return date.substr(0, 7);
}

// ---------- File storage ----------

void saveExpenses() {
    ofstream file(EXPENSE_FILE);
    if (!file) {
        cout << "Error: Could not save expenses.\n";
        return;
    }

    file << fixed << setprecision(2);
    for (const auto& e : expenses) {
        file << e.id << '|'
             << e.date << '|'
             << e.category << '|'
             << e.description << '|'
             << e.amount << '\n';
    }
}

void loadExpenses() {
    ifstream file(EXPENSE_FILE);
    if (!file) return;

    string line;
    while (getline(file, line)) {
        stringstream ss(line);
        string idText, date, category, description, amountText;

        if (!getline(ss, idText, '|') ||
            !getline(ss, date, '|') ||
            !getline(ss, category, '|') ||
            !getline(ss, description, '|') ||
            !getline(ss, amountText)) {
            continue;
        }

        try {
            int id = stoi(idText);
            double amount = stod(amountText);

            if (id > 0 && validDate(date) &&
                !category.empty() && isfinite(amount) && amount > 0) {
                expenses.push_back(
                    {id, date, category, description, amount}
                );
                nextId = max(nextId, id + 1);
            }
        } catch (...) {
            // Ignore malformed records.
        }
    }
}

void saveBudgets() {
    ofstream file(BUDGET_FILE);
    if (!file) {
        cout << "Error: Could not save budgets.\n";
        return;
    }

    file << fixed << setprecision(2);
    for (const auto& item : budgets) {
        file << item.first << '|' << item.second << '\n';
    }
}

void loadBudgets() {
    ifstream file(BUDGET_FILE);
    if (!file) return;

    string line;
    while (getline(file, line)) {
        size_t pos = line.find('|');
        if (pos == string::npos) continue;

        string month = line.substr(0, pos);
        string amountText = line.substr(pos + 1);

        try {
            double amount = stod(amountText);
            if (validMonth(month) && isfinite(amount) && amount >= 0)
                budgets[month] = amount;
        } catch (...) {
            // Ignore malformed records.
        }
    }
}

// ---------- Expense calculations and display ----------

double totalForMonth(const string& month) {
    double total = 0;
    for (const auto& e : expenses) {
        if (getMonth(e.date) == month)
            total += e.amount;
    }
    return total;
}

void printExpenseTable(const vector<Expense>& list) {
    if (list.empty()) {
        cout << "\nNo expenses found.\n";
        return;
    }

    cout << '\n'
         << left << setw(5) << "ID"
         << setw(13) << "Date"
         << setw(16) << "Category"
         << right << setw(12) << "Amount"
         << "   Description\n";

    cout << string(78, '-') << '\n';
    double total = 0;

    for (const auto& e : list) {
        cout << left << setw(5) << e.id
             << setw(13) << e.date
             << setw(16) << e.category
             << right << setw(12) << fixed << setprecision(2)
             << e.amount << "   " << e.description << '\n';
        total += e.amount;
    }

    cout << string(78, '-') << '\n';
    cout << "Total: Rs. " << fixed << setprecision(2)
         << total << "\n";
}

// ---------- Menu operations ----------

void addExpense() {
    cout << "\n========== ADD EXPENSE ==========\n";

    string date = readDate("Date (YYYY-MM-DD): ");
    string category = cleanField(readLine("Category: "));
    while (category.empty()) {
        cout << "Category cannot be empty.\n";
        category = cleanField(readLine("Category: "));
    }

    double amount = readAmount("Amount (Rs.): ");
    string description = cleanField(readLine("Description: "));

    expenses.push_back(
        {nextId++, date, category, description, amount}
    );
    saveExpenses();

    cout << "Expense added successfully!\n";
}

void viewExpenses() {
    cout << "\n========== ALL EXPENSES ==========\n";
    printExpenseTable(expenses);
}

void searchExpense() {
    cout << "\n========== SEARCH EXPENSES ==========\n";
    cout << "1. Search by date\n";
    cout << "2. Search by category\n";

    int choice = readInt("Choose: ", 1, 2);
    string key;

    if (choice == 1)
        key = readDate("Enter date (YYYY-MM-DD): ");
    else
        key = cleanField(readLine("Enter category: "));

    vector<Expense> results;

    for (const auto& e : expenses) {
        if ((choice == 1 && e.date == key) ||
            (choice == 2 &&
             e.category.find(key) != string::npos)) {
            results.push_back(e);
        }
    }

    printExpenseTable(results);
}

void editExpense() {
    cout << "\n========== EDIT EXPENSE ==========\n";
    int id = readInt("Enter expense ID: ", 1,
                     numeric_limits<int>::max());

    auto it = find_if(expenses.begin(), expenses.end(),
        [id](const Expense& e) { return e.id == id; });

    if (it == expenses.end()) {
        cout << "Expense ID not found.\n";
        return;
    }

    cout << "Current expense:\n";
    printExpenseTable(vector<Expense>{*it});

    cout << "Enter new details:\n";
    it->date = readDate("New date (YYYY-MM-DD): ");

    string category = cleanField(readLine(
        "New category (Enter to keep current): "));
    if (!category.empty()) it->category = category;

    string description = cleanField(readLine(
        "New description (Enter to keep current): "));
    if (!description.empty()) it->description = description;

    if (readInt("Change amount? (1=Yes, 0=No): ", 0, 1) == 1)
        it->amount = readAmount("New amount (Rs.): ");

    saveExpenses();
    cout << "Expense updated successfully!\n";
}

void deleteExpense() {
    cout << "\n========== DELETE EXPENSE ==========\n";
    int id = readInt("Enter expense ID: ", 1,
                     numeric_limits<int>::max());

    auto it = find_if(expenses.begin(), expenses.end(),
        [id](const Expense& e) { return e.id == id; });

    if (it == expenses.end()) {
        cout << "Expense ID not found.\n";
        return;
    }

    cout << "Expense: " << it->category
         << " | Rs. " << fixed << setprecision(2)
         << it->amount << " | " << it->description << '\n';

    if (readInt("Delete this expense? (1=Yes, 0=No): ", 0, 1) == 1) {
        expenses.erase(it);
        saveExpenses();
        cout << "Expense deleted successfully!\n";
    } else {
        cout << "Deletion cancelled.\n";
    }
}

void setMonthlyBudget() {
    cout << "\n========== SET MONTHLY BUDGET ==========\n";
    string month = readMonth("Month (YYYY-MM): ");
    double amount = readAmount("Budget (Rs.): ", true);

    budgets[month] = amount;
    saveBudgets();

    cout << "Budget saved for " << month << ".\n";
    double spent = totalForMonth(month);

    cout << "Amount spent: Rs. " << fixed << setprecision(2)
         << spent << '\n';
    cout << "Remaining budget: Rs. "
         << amount - spent << '\n';

    if (spent > amount)
        cout << "Warning: You have exceeded your budget!\n";
}

void monthlyReport() {
    cout << "\n========== MONTHLY REPORT ==========\n";
    string month = readMonth("Month (YYYY-MM): ");

    map<string, double> categoryTotals;
    double total = 0;

    for (const auto& e : expenses) {
        if (getMonth(e.date) == month) {
            categoryTotals[e.category] += e.amount;
            total += e.amount;
        }
    }

    cout << "\nReport for " << month << "\n";
    cout << "Category-wise spending:\n";

    if (categoryTotals.empty()) {
        cout << "No expenses recorded for this month.\n";
    } else {
        for (const auto& item : categoryTotals) {
            cout << "  " << left << setw(20) << item.first
                 << " Rs. " << fixed << setprecision(2)
                 << item.second << '\n';
        }
    }

    cout << "\nTotal spending: Rs. "
         << fixed << setprecision(2) << total << '\n';

    auto it = budgets.find(month);
    if (it != budgets.end()) {
        cout << "Monthly budget: Rs. " << it->second << '\n';
        cout << "Remaining budget: Rs. "
             << it->second - total << '\n';

        if (total > it->second)
            cout << "Warning: Budget exceeded!\n";
    } else {
        cout << "No budget set for this month.\n";
    }
}

void showMenu() {
    cout << "\n====================================\n";
    cout << "     PERSONAL EXPENSES TRACKER\n";
    cout << "====================================\n";
    cout << "1. Add Expense\n";
    cout << "2. View All Expenses\n";
    cout << "3. Search Expenses\n";
    cout << "4. Edit Expense\n";
    cout << "5. Delete Expense\n";
    cout << "6. Set Monthly Budget\n";
    cout << "7. Generate Monthly Report\n";
    cout << "8. Savings Goals\n";
    cout << "9. 7-Day No-Spend Challenge\n";
    cout << "10. Exit\n";
    cout << "====================================\n";
}


// ---------- Savings goals storage and operations ----------
void saveGoals() {
    ofstream file(GOAL_FILE);
    if (!file) { cout << "Error: Could not save savings goals.\n"; return; }
    file << fixed << setprecision(2);
    for (const auto& g : goals)
        file << g.id << '|' << g.name << '|' << g.target << '|'
             << g.saved << '|' << g.deadline << '\n';
}

void loadGoals() {
    ifstream file(GOAL_FILE);
    if (!file) return;
    string line;
    while (getline(file, line)) {
        stringstream ss(line); string idText, name, targetText, savedText, deadline;
        if (!getline(ss,idText,'|') || !getline(ss,name,'|') ||
            !getline(ss,targetText,'|') || !getline(ss,savedText,'|') ||
            !getline(ss,deadline)) continue;
        try {
            int id=stoi(idText); double target=stod(targetText), saved=stod(savedText);
            if(id>0 && !name.empty() && isfinite(target) && target>0 &&
               isfinite(saved) && saved>=0 && validDate(deadline)) {
                goals.push_back({id,name,target,saved,deadline});
                nextGoalId=max(nextGoalId,id+1);
            }
        } catch (...) { }
    }
}

int monthsUntil(const string& deadline) {
    time_t now=time(nullptr); tm *local=localtime(&now);
    int currentYear=local ? local->tm_year+1900 : 2026;
    int currentMonth=local ? local->tm_mon+1 : 1;
    int deadlineYear=stoi(deadline.substr(0,4));
    int deadlineMonth=stoi(deadline.substr(5,2));
    return max(1,(deadlineYear-currentYear)*12+(deadlineMonth-currentMonth));
}

void showGoals() {
    cout << "\n========== SAVINGS GOALS ==========";
    if(goals.empty()){ cout << "\nNo savings goals yet.\n"; return; }
    for(const auto& g:goals) {
        double remaining=max(0.0,g.target-g.saved);
        double pct=min(100.0,(g.saved/g.target)*100.0);
        cout << "\n\nID: " << g.id << " | " << g.name
             << "\nTarget: Rs. " << fixed << setprecision(2) << g.target
             << " | Saved: Rs. " << g.saved
             << " | Remaining: Rs. " << remaining
             << "\nDeadline: " << g.deadline
             << " | Progress: " << setprecision(1) << pct << "%"
             << "\nMonthly savings needed: Rs. " << setprecision(2)
             << (remaining/monthsUntil(g.deadline));
        if(g.saved>=g.target) cout << "  [GOAL COMPLETED]";
    }
    cout << '\n';
}

void addGoal() {
    cout << "\n========== ADD SAVINGS GOAL ==========" << '\n';
    string name=cleanField(readLine("Goal name: "));
    while(name.empty()){ cout << "Name cannot be empty.\n"; name=cleanField(readLine("Goal name: ")); }
    double target=readAmount("Target amount (Rs.): ");
    double saved=readAmount("Already saved (Rs., 0 allowed): ",true);
    string deadline=readDate("Deadline (YYYY-MM-DD): ");
    goals.push_back({nextGoalId++,name,target,saved,deadline});
    saveGoals(); cout << "Savings goal added!\n";
}

void updateGoal() {
    showGoals(); if(goals.empty()) return;
    int id=readInt("Enter goal ID to update saved amount: ",1,numeric_limits<int>::max());
    auto it=find_if(goals.begin(),goals.end(),[id](const SavingsGoal& g){return g.id==id;});
    if(it==goals.end()){ cout << "Goal ID not found.\n"; return; }
    it->saved=readAmount("New total saved amount (Rs.): ",true);
    saveGoals(); cout << "Goal progress updated!\n";
}

void deleteGoal() {
    showGoals(); if(goals.empty()) return;
    int id=readInt("Enter goal ID to delete: ",1,numeric_limits<int>::max());
    auto it=find_if(goals.begin(),goals.end(),[id](const SavingsGoal& g){return g.id==id;});
    if(it==goals.end()){ cout << "Goal ID not found.\n"; return; }
    if(readInt("Delete this goal? (1=Yes, 0=No): ",0,1)==1){
        goals.erase(it); saveGoals(); cout << "Goal deleted.\n";
    } else cout << "Deletion cancelled.\n";
}

void savingsGoalsMenu() {
    while(true) {
        cout << "\n====== SAVINGS GOALS ======\n1. Add goal\n2. View goals and calculate progress\n3. Update saved amount\n4. Delete goal\n5. Back to main menu\n";
        int choice=readInt("Choose: ",1,5);
        if(choice==1) addGoal();
        else if(choice==2) showGoals();
        else if(choice==3) updateGoal();
        else if(choice==4) deleteGoal();
        else return;
    }
}

// ---------- 7-Day No-Spend Challenge ----------

string addDaysToDateCLI(const string& d, int days) {
    if (d.size() < 10) return d;
    tm t = {};
    t.tm_year = stoi(d.substr(0, 4)) - 1900;
    t.tm_mon  = stoi(d.substr(5, 2)) - 1;
    t.tm_mday = stoi(d.substr(8, 2)) + days;
    t.tm_isdst = -1;
    mktime(&t);
    char buf[16];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    return buf;
}

string getTodayDateCLI() {
    time_t now = time(nullptr);
    tm* local = localtime(&now);
    char buf[16];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d",
             local ? local->tm_year + 1900 : 2026,
             local ? local->tm_mon + 1 : 1,
             local ? local->tm_mday : 1);
    return buf;
}

bool isNonEssentialCLI(const string& cat, const string& nonEssList) {
    if (nonEssList.empty()) {
        return (cat != "Bills" && cat != "Healthcare" && cat != "Education");
    }
    stringstream ss(nonEssList);
    string token;
    while (getline(ss, token, ',')) {
        size_t s = token.find_first_not_of(" \t");
        size_t e = token.find_last_not_of(" \t");
        if (s != string::npos && e != string::npos) token = token.substr(s, e - s + 1);
        if (token == cat) return true;
    }
    return false;
}

void saveChallenges() {
    ofstream file(CHALLENGE_FILE);
    if (!file) { cout << "Error: Could not save challenges.\n"; return; }
    file << fixed << setprecision(2);
    for (const auto& c : challenges) {
        file << c.id << '|' << c.name << '|' << c.startDate << '|'
             << c.endDate << '|' << c.durationDays << '|'
             << c.targetSavings << '|' << c.nonEssentialCats << '|'
             << c.status << '|' << c.notes << '\n';
    }
}

void loadChallenges() {
    ifstream file(CHALLENGE_FILE);
    if (!file) return;
    string line;
    while (getline(file, line)) {
        stringstream ss(line);
        string idStr, name, start, end, durStr, targetStr, cats, status, notes;
        if (!getline(ss, idStr, '|') || !getline(ss, name, '|') ||
            !getline(ss, start, '|') || !getline(ss, end, '|') ||
            !getline(ss, durStr, '|') || !getline(ss, targetStr, '|') ||
            !getline(ss, cats, '|') || !getline(ss, status, '|') ||
            !getline(ss, notes)) continue;
        try {
            int id = stoi(idStr);
            int dur = stoi(durStr);
            double target = stod(targetStr);
            if (id > 0 && !name.empty() && validDate(start)) {
                challenges.push_back({id, name, start, end, dur, target, cats, status, notes});
                nextChallengeId = max(nextChallengeId, id + 1);
            }
        } catch (...) {}
    }
}

void showChallenges() {
    cout << "\n========== NO-SPEND CHALLENGES ==========";
    if (challenges.empty()) {
        cout << "\nNo challenges recorded yet. Start a 7-day challenge to save more!\n";
        return;
    }

    string today = getTodayDateCLI();

    for (const auto& c : challenges) {
        double nonEssentialSpent = 0.0;
        map<string, double> dailySpent;

        for (const auto& e : expenses) {
            if (e.date >= c.startDate && e.date <= c.endDate) {
                if (isNonEssentialCLI(e.category, c.nonEssentialCats)) {
                    nonEssentialSpent += e.amount;
                    dailySpent[e.date] += e.amount;
                }
            }
        }

        int cleanDays = 0;
        int failedDays = 0;
        for (int i = 0; i < c.durationDays; ++i) {
            string d = addDaysToDateCLI(c.startDate, i);
            if (d <= today) {
                if (dailySpent[d] > 0.001) failedDays++;
                else cleanDays++;
            }
        }

        double savingsAchieved = max(0.0, c.targetSavings - nonEssentialSpent);

        cout << "\n\nID: " << c.id << " | " << c.name << " [" << c.status << "]"
             << "\nDuration: " << c.startDate << " to " << c.endDate << " (" << c.durationDays << " days)"
             << "\nRestricted categories: " << c.nonEssentialCats
             << "\nTarget Savings: Rs. " << fixed << setprecision(2) << c.targetSavings
             << " | Non-essential Spent: Rs. " << nonEssentialSpent
             << " | Protected Savings: Rs. " << savingsAchieved
             << "\nClean Days: " << cleanDays << " / " << c.durationDays
             << " | Violations: " << failedDays;

        if (!c.notes.empty()) cout << "\nRules/Notes: " << c.notes;

        cout << "\n7-Day Tracker:";
        for (int i = 0; i < c.durationDays; ++i) {
            string d = addDaysToDateCLI(c.startDate, i);
            cout << "\n  Day " << (i + 1) << " (" << d << "): ";
            if (d > today) cout << "[Upcoming]";
            else if (dailySpent[d] > 0.001) cout << "[Spent Rs. " << dailySpent[d] << "]";
            else cout << "[CLEAN - Rs. 0]";
        }

        if (cleanDays == c.durationDays && c.status == "active") {
            cout << "\n  >>> CONGRATULATIONS! 100% CLEAN 7-DAY CHALLENGE COMPLETED! <<<";
        }
    }
    cout << '\n';
}

void addChallenge() {
    cout << "\n========== START 7-DAY NO-SPEND CHALLENGE ==========\n";
    string name = cleanField(readLine("Challenge Name (Enter for default '7-Day No-Spend Challenge'): "));
    if (name.empty()) name = "7-Day No-Spend Challenge";

    string start = readDate("Start Date (YYYY-MM-DD, e.g. " + getTodayDateCLI() + "): ");
    int duration = readInt("Duration in days (e.g. 7): ", 1, 90);
    string end = addDaysToDateCLI(start, duration - 1);

    double target = readAmount("Target Savings to achieve (Rs.): ", true);
    string cats = cleanField(readLine("Non-essential categories (Enter for Food & Dining, Shopping, Entertainment, Others): "));
    if (cats.empty()) cats = "Food & Dining, Shopping, Entertainment, Others";

    string notes = cleanField(readLine("Rules / Motivation note: "));

    challenges.push_back({nextChallengeId++, name, start, end, duration, target, cats, "active", notes});
    saveChallenges();

    cout << "\nChallenge started successfully! Challenge ends on " << end << ".\n";
}

void updateChallenge() {
    showChallenges();
    if (challenges.empty()) return;

    int id = readInt("Enter Challenge ID to update: ", 1, numeric_limits<int>::max());
    auto it = find_if(challenges.begin(), challenges.end(), [id](const NoSpendChallenge& c) { return c.id == id; });
    if (it == challenges.end()) { cout << "Challenge ID not found.\n"; return; }

    cout << "1. Mark as Completed\n2. Mark as Forfeited/Failed\n3. Mark as Active\n";
    int choice = readInt("Choose: ", 1, 3);
    if (choice == 1) it->status = "completed";
    else if (choice == 2) it->status = "failed";
    else if (choice == 3) it->status = "active";

    saveChallenges();
    cout << "Challenge updated!\n";
}

void deleteChallenge() {
    showChallenges();
    if (challenges.empty()) return;

    int id = readInt("Enter Challenge ID to delete: ", 1, numeric_limits<int>::max());
    auto it = find_if(challenges.begin(), challenges.end(), [id](const NoSpendChallenge& c) { return c.id == id; });
    if (it == challenges.end()) { cout << "Challenge ID not found.\n"; return; }

    if (readInt("Delete this challenge? (1=Yes, 0=No): ", 0, 1) == 1) {
        challenges.erase(it);
        saveChallenges();
        cout << "Challenge deleted.\n";
    } else {
        cout << "Deletion cancelled.\n";
    }
}

void noSpendChallengeMenu() {
    while (true) {
        cout << "\n====== 7-DAY NO-SPEND CHALLENGE ======\n"
             << "1. Start new challenge\n"
             << "2. View challenges & 7-day progress\n"
             << "3. Update challenge status\n"
             << "4. Delete challenge\n"
             << "5. Back to main menu\n";
        int choice = readInt("Choose: ", 1, 5);
        if (choice == 1) addChallenge();
        else if (choice == 2) showChallenges();
        else if (choice == 3) updateChallenge();
        else if (choice == 4) deleteChallenge();
        else return;
    }
}

// ---------- Main program ----------

int main() {
    loadExpenses();
    loadBudgets();
    loadGoals();
    loadChallenges();

    cout << "Welcome to Personal Expenses Tracker!\n";

    bool running = true;
    while (running) {
        showMenu();
        int choice = readInt("Enter your choice: ", 1, 10);

        switch (choice) {
            case 1: addExpense(); break;
            case 2: viewExpenses(); break;
            case 3: searchExpense(); break;
            case 4: editExpense(); break;
            case 5: deleteExpense(); break;
            case 6: setMonthlyBudget(); break;
            case 7: monthlyReport(); break;
            case 8: savingsGoalsMenu(); break;
            case 9: noSpendChallengeMenu(); break;
            case 10:
                saveExpenses();
                saveBudgets();
                saveGoals();
                saveChallenges();
                cout << "Thank you for using the tracker!\n";
                running = false;
                break;
        }
    }

    return 0;
}
