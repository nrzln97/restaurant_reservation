

#define _CRT_SECURE_NO_WARNINGS 
#define NOMINMAX                

#include <iostream>
#include <string>
#include <vector>
#include <iomanip>
#include <conio.h>      
#include <mysql.h>      
#include <fstream>      
#include <ctime>        
#include <sstream>      
#include <limits>        
#include <algorithm>    
#include <tuple> 
#include <map> 
#include <cctype> 

using namespace std;

// ==========================================
// 1. UTILITY CLASSES (UI ENHANCED)
// ==========================================

class Logger {
private:
    static const string LOG_FILENAME;
    static string getCurrentTimestamp() {
        time_t now = time(0);
        struct tm tstruct = *localtime(&now);
        char buf[80];
        strftime(buf, sizeof(buf), "%Y-%m-%d %X", &tstruct);
        return string(buf);
    }
public:
    static void logInfo(const string& action) {
        ofstream file(LOG_FILENAME, ios::app);
        if (file.is_open()) { file << "[INFO]       " << getCurrentTimestamp() << " : " << action << endl; file.close(); }
    }
    static void logError(const string& errorMsg) {
        ofstream file(LOG_FILENAME, ios::app);
        if (file.is_open()) { file << "[ERROR]      " << getCurrentTimestamp() << " : " << errorMsg << endl; file.close(); }
    }
};
const string Logger::LOG_FILENAME = "system_audit_log.txt";

class InputValidator {
public:
    static void clearScreen() { system("cls"); }

    static void printLogo() {
        cout << R"(
  ____      _    ____    _ __   __ _    _   _  ____ 
 |  _ \    / \  / ___|  / \\ \ / // \  | \ | |/ ___|
 | |_) |  / _ \ \___ \ / _ \\ V // _ \ |  \| | |  _ 
 |  _ <  / ___ \ ___) / ___ \| |/ ___ \| |\  | |_| |
 |_| \_\/_/   \_\____/_/   \_\_/_/   \_\_| \_|\____|
        Premium Dining Experience System)" << endl;
    }

    static void printHeader(string title) {
        clearScreen();
        printLogo();
        cout << "\n  " << string(60, '=') << endl;
        cout << "   " << title << endl;
        cout << "  " << string(60, '=') << endl;
    }

    static void printSubHeader(string title) {
        cout << "\n  [" << title << "]" << endl;
        cout << "  " << string(title.length() + 2, '-') << endl;
    }

    static void pause() {
        cout << "\n  [Press Any Key To Continue]";
        (void)_getch();
    }

    static int getInt(string prompt) {
        int value;
        while (true) {
            cout << "  " << prompt;
            if (cin >> value) { if (cin.peek() == '\n') { cin.ignore(); return value; } }
            cout << "  [!] Invalid Input. Please enter a number." << endl;
            cin.clear(); cin.ignore(numeric_limits<streamsize>::max(), '\n');
        }
    }

    static double getDouble(string prompt) {
        double value;
        while (true) {
            cout << "  " << prompt;
            if (cin >> value) { if (cin.peek() == '\n') { cin.ignore(); return value; } }
            cout << "  [!] Invalid Input. Please enter a number." << endl;
            cin.clear(); cin.ignore(numeric_limits<streamsize>::max(), '\n');
        }
    }

    static string getMaskedInput(string prompt) {
        cout << "  " << prompt;
        string pass = ""; char ch;
        while ((ch = _getch()) != 13) {
            if (ch == 8) { if (!pass.empty()) { pass.pop_back(); cout << "\b \b"; } }
            else { pass += ch; cout << "*"; }
        }
        cout << endl; return pass;
    }

    static string getString(string prompt, int minLen = 1) {
        string input;
        while (true) {
            cout << "  " << prompt; getline(cin, input);
            if (input.length() >= minLen) return input;
            cout << "  [!] Input too short." << endl;
        }
    }

    static bool validatePasswordComplexity(const string& password) {
        if (password.length() < 6) { cout << "  [Weak] Min 6 chars." << endl; return false; }
        bool hasDigit = false, hasAlpha = false;
        for (char c : password) { if (isdigit(c)) hasDigit = true; if (isalpha(c)) hasAlpha = true; }
        if (!hasDigit || !hasAlpha) { cout << "  [Weak] Needs letters & numbers." << endl; return false; }
        return true;
    }
};

class DatabaseManager {
private:
    MYSQL* conn;
    static DatabaseManager* instance;
    DatabaseManager() {
        conn = mysql_init(nullptr);
        if (!conn) exit(1);
        conn = mysql_real_connect(conn, "localhost", "root", "", "restaurantdb", 3306, NULL, 0);
        if (!conn) { cerr << "[CRITICAL] DB Connection Failed: " << mysql_error(conn) << endl; system("pause"); exit(1); }
    }
public:
    static DatabaseManager* getInstance() { if (!instance) instance = new DatabaseManager(); return instance; }
    MYSQL* getConnection() { return conn; }
    bool executeQuery(const string& query) {
        if (mysql_query(conn, query.c_str())) { Logger::logError("Query Failed: " + query + " | " + mysql_error(conn)); return false; }
        return true;
    }
    MYSQL_RES* fetchResult(const string& query) {
        if (mysql_query(conn, query.c_str())) { Logger::logError("Select Failed: " + query + " | " + mysql_error(conn)); return nullptr; }
        return mysql_store_result(conn);
    }
};
DatabaseManager* DatabaseManager::instance = nullptr;



class User {
private:
    int userID, points;
    string username, role, fullName, email;
public:
    User(int id, string u, string r, string fn, string mail, int pts)
        : userID(id), username(u), role(r), fullName(fn), email(mail), points(pts) {
    }
    int getUserID() const { return userID; }
    string getUsername() const { return username; }
    string getRole() const { return role; }
    string getFullName() const { return fullName; }
    int getPoints() const { return points; }
    void addPoints(int p) { points += p; }
    bool isAdmin() const { return role == "admin"; }
    bool isStaff() const { return role == "staff"; }
    bool isCustomer() const { return role == "customer"; }
};

class GlobalSession {
public:
    static User* currentUser;
    static bool isLoggedIn() { return currentUser != nullptr; }
    static void logout() {
        if (currentUser) { Logger::logInfo("Logout: " + currentUser->getUsername()); delete currentUser; currentUser = nullptr; }
    }
    static void login(User* user) { currentUser = user; Logger::logInfo("Login: " + user->getUsername()); }
};
User* GlobalSession::currentUser = nullptr;

// ==========================================
// 3. CONTROLLERS
// ==========================================

class MenuController {
public:
    // --- DAILY STOCK RESET LOGIC ---
    void processDailyStockReset() {
        time_t now = time(0);
        struct tm tstruct = *localtime(&now);
        char buf[12];
        strftime(buf, sizeof(buf), "%Y-%m-%d", &tstruct);
        string today(buf);

        ifstream inFile("system_date_tracker.txt");
        string lastDate = "";
        if (inFile.is_open()) {
            getline(inFile, lastDate);
            inFile.close();
        }

        if (lastDate != today) {
            cout << "\n  [System] New Day Detected (" << today << ")." << endl;
            cout << "  [Action] Restocking kitchen inventory..." << endl;
            DatabaseManager::getInstance()->executeQuery("UPDATE menu SET stock = 50 WHERE is_active = 1");
            ofstream outFile("system_date_tracker.txt");
            if (outFile.is_open()) { outFile << today; outFile.close(); }
            cout << "  [Success] Fresh stock available." << endl;
            Logger::logInfo("Daily Stock Reset Triggered for " + today);

            // FIX: Added pause so user can read the message
            cout << "\n  [NOTE] System has updated for the new day.";
            InputValidator::pause();
        }
    }

    void checkLowStock() {
        stringstream ss;
        ss << "SELECT name, stock FROM menu WHERE stock < 5 AND is_active = 1";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(ss.str());

        if (res && mysql_num_rows(res) > 0) {
            cout << "\n  [!] KITCHEN ALERT: LOW STOCK [!]" << endl;
            cout << "  " << string(40, '-') << endl;
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                cout << "   * " << left << setw(20) << row[0] << " (Only " << row[1] << " left)" << endl;
            }
            cout << "  " << string(40, '-') << endl;
            cout << "  Please inform Admin to restock immediately." << endl;
            cout << "\n  [Press Any Key To Enter Dashboard]";
            (void)_getch();
        }
        if (res) mysql_free_result(res);
    }

    void viewMenu(bool adminView = false, bool forceCategorized = false) {
        bool showCategorized = forceCategorized;
        if (!adminView && !forceCategorized) {
            InputValidator::printSubHeader("View Mode");
            cout << "  1. Simple List\n  2. Categorized View\n";
            int viewChoice = InputValidator::getInt("Select Choice: ");
            if (viewChoice == 2) showCategorized = true;
        }

        bool showStock = (GlobalSession::currentUser->getRole() != "customer");
        string query = "SELECT menu_id, name, price, stock, category, is_active, description FROM menu";
        if (!adminView) query += " WHERE is_active = 1 AND stock > 0";
        query += " ORDER BY category, name";

        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(query);
        if (!res) return;

        if (showCategorized) {
            cout << "\n  === RASAYANG MENU ===" << endl;
            string currentCat = "";
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                string rowCat = row[4] ? row[4] : "Other";
                if (rowCat != currentCat) {
                    currentCat = rowCat;
                    cout << "\n  [ " << currentCat << " ]" << endl;
                    cout << "  " << string(95, '=') << endl;
                    cout << "  " << left << setw(5) << "ID" << setw(30) << "Item Name" << setw(12) << "Price";
                    if (showStock) cout << setw(8) << "Stock";
                    cout << "Description" << endl;
                    cout << "  " << string(95, '-') << endl;
                }
                string status = (string(row[5]) == "1") ? "" : "(Deleted)";
                string desc = row[6] ? row[6] : "";

                cout << "  " << left << setw(5) << row[0] << setw(30) << row[1] << "RM " << setw(9) << row[2];
                if (showStock) cout << setw(8) << row[3];
                cout << setw(30) << desc << status << endl;
            }
        }
        else {
            cout << "\n  " << string(110, '=') << endl;
            cout << "  " << left << setw(5) << "ID" << setw(30) << "Item Name" << setw(12) << "Price";
            if (showStock) cout << setw(8) << "Stock";
            cout << setw(15) << "Category" << setw(30) << "Description" << "Status" << endl;
            cout << "  " << string(110, '=') << endl;
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                string status = (string(row[5]) == "1") ? "Active" : "Deleted";
                string desc = row[6] ? row[6] : "";
                cout << "  " << left << setw(5) << row[0] << setw(30) << row[1] << "RM " << setw(9) << row[2];
                if (showStock) cout << setw(8) << row[3];
                cout << setw(15) << row[4] << setw(30) << desc << (adminView ? status : "") << endl;
            }
        }
        mysql_free_result(res);
    }

    // --- MANUAL RESTOCK FUNCTION ---
    void restockItem() {
        InputValidator::printHeader("RESTOCK INVENTORY");
        viewMenu(true, false);
        int id = InputValidator::getInt("\n  Enter Menu ID to Restock (0 to cancel): ");
        if (id == 0) return;

        int qty = InputValidator::getInt("  Quantity to ADD: ");
        if (qty > 0) {
            stringstream ss;
            ss << "UPDATE menu SET stock = stock + " << qty << " WHERE menu_id=" << id;
            if (DatabaseManager::getInstance()->executeQuery(ss.str())) {
                cout << "\n  [Success] Stock updated successfully." << endl;
                Logger::logInfo("Admin Restocked Item ID " + to_string(id) + " by " + to_string(qty) + " units.");
            }
        }
        else {
            cout << "  [Error] Quantity must be positive." << endl;
        }
        InputValidator::pause();
    }

    void addItem() {
        InputValidator::printHeader("ADD NEW DISH");
        string name = InputValidator::getString("  Dish Name: ");
        string desc = InputValidator::getString("  Description: ");
        string cat = InputValidator::getString("  Category (Main/Drink/Dessert): ");
        double price = InputValidator::getDouble("  Price (RM): ");
        int stock = InputValidator::getInt("  Initial Stock: ");
        stringstream ss; ss << "INSERT INTO menu (name, description, price, stock, category, is_active) VALUES ('" << name << "','" << desc << "'," << price << "," << stock << ",'" << cat << "',1)";
        if (DatabaseManager::getInstance()->executeQuery(ss.str())) { cout << "\n  [Success] Item Added to Menu." << endl; }
        InputValidator::pause();
    }

    void deleteItem() {
        InputValidator::printHeader("REMOVE DISH");
        viewMenu(true, false);
        int id = InputValidator::getInt("\n  Enter ID to remove (0 to cancel): ");
        if (id == 0) return;
        stringstream ss; ss << "UPDATE menu SET is_active=0 WHERE menu_id=" << id;
        if (DatabaseManager::getInstance()->executeQuery(ss.str())) cout << "\n  [Success] Item removed from menu." << endl;
        InputValidator::pause();
    }
};

class OrderController {
private:
    void generateReceipt(const vector<tuple<int, string, double, int>>& cart, double total, string date, double discount, double surcharge) {
        string filename = "Receipt_" + GlobalSession::currentUser->getUsername() + "_" + to_string(time(0)) + ".txt";
        ofstream file(filename);

        // --- PRINT TO FILE ---
        if (file.is_open()) {
            file << "======================================\n";
            file << "          RASAYANG RESTAURANT         \n";
            file << "        Authentic Malay Cuisine       \n";
            file << "======================================\n";
            file << " Customer: " << GlobalSession::currentUser->getFullName() << "\n";
            file << " Date:     " << (date.empty() ? "Walk-in" : date) << "\n";
            file << "--------------------------------------\n";
            file << left << setw(20) << "Item" << setw(5) << "Qty" << right << setw(10) << "Price" << "\n";
            file << "--------------------------------------\n";
            for (const auto& item : cart) {
                file << left << setw(20) << get<1>(item).substr(0, 19)
                    << setw(5) << get<3>(item)
                    << "RM " << right << setw(7) << fixed << setprecision(2) << (get<2>(item) * get<3>(item)) << endl;
            }
            file << "--------------------------------------\n";
            if (surcharge > 0) file << left << setw(25) << "Table Surcharge" << "RM " << right << setw(7) << surcharge << endl;
            if (discount > 0)  file << left << setw(25) << "Discount" << "-RM" << right << setw(7) << discount << endl;
            file << "======================================\n";
            file << left << setw(25) << "TOTAL PAID" << "RM " << right << setw(7) << total << endl;
            file << "======================================\n";
            file << "      Thank you for dining with us!   \n";
            file.close();
        }

        // --- PRINT TO CONSOLE ---
        cout << "\n";
        cout << "  /======================================\\" << endl;
        cout << "  |          RASAYANG RESTAURANT         |" << endl;
        cout << "  |        Authentic Malay Cuisine       |" << endl;
        cout << "  |======================================|" << endl;
        cout << "  | Customer: " << left << setw(23) << GlobalSession::currentUser->getFullName().substr(0, 23) << "|" << endl;
        cout << "  | Date:     " << left << setw(23) << (date.empty() ? "Walk-in" : date) << "|" << endl;
        cout << "  |--------------------------------------|" << endl;
        for (const auto& item : cart) {
            cout << "  | " << left << setw(18) << get<1>(item).substr(0, 18)
                << " x" << setw(3) << get<3>(item)
                << " RM " << right << setw(7) << fixed << setprecision(2) << (get<2>(item) * get<3>(item)) << " |" << endl;
        }
        cout << "  |--------------------------------------|" << endl;
        if (surcharge > 0) cout << "  | Table Surcharge          RM " << right << setw(7) << surcharge << " |" << endl;
        if (discount > 0)  cout << "  | Discount                -RM " << right << setw(7) << discount << " |" << endl;
        cout << "  |======================================|" << endl;
        cout << "  | TOTAL PAID               RM " << right << setw(7) << total << " |" << endl;
        cout << "  \\======================================/" << endl;
        cout << "\n  [System] Receipt saved to: " << filename << endl;
    }

public:
    void placeOrder(string preOrderDate = "") {
        vector<tuple<int, string, double, int>> cart;
        MenuController menuCtrl;
        bool ordering = true;
        InputValidator::printHeader(preOrderDate.empty() ? "POS SYSTEM" : "PRE-ORDER: " + preOrderDate);

        string orderType = "Walk-in";
        double tableSurcharge = 0.0;

        // --- CUSTOMER LOGIC ---
        if (preOrderDate.empty() && GlobalSession::currentUser->isCustomer()) {
            time_t now = time(0);
            struct tm tstruct = *localtime(&now);
            char buf[12];
            strftime(buf, sizeof(buf), "%Y-%m-%d", &tstruct);
            string today(buf);

            // 1. Check for Future Reservations (Pre-order Linking)
            stringstream qFut;
            qFut << "SELECT r.res_id, r.res_date, r.session_slot, t.surcharge "
                << "FROM reservations r JOIN tables t ON r.table_id = t.table_id "
                << "WHERE r.user_id=" << GlobalSession::currentUser->getUserID()
                << " AND r.res_date >= '" << today << "' AND r.status='Confirmed' ORDER BY r.res_date ASC";

            MYSQL_RES* resFut = DatabaseManager::getInstance()->fetchResult(qFut.str());
            bool linked = false;

            if (resFut && mysql_num_rows(resFut) > 0) {
                cout << "  [System] You have upcoming reservations. Link this order?" << endl;
                cout << "  " << string(50, '-') << endl;
                MYSQL_ROW row;
                map<int, string> resMap;
                map<int, double> priceMap;

                while ((row = mysql_fetch_row(resFut))) {
                    int rid = atoi(row[0]);
                    string rdate = row[1];
                    string sess = (string(row[2]) == "1") ? "Morning" : (string(row[2]) == "2" ? "Afternoon" : "Night");
                    double sur = row[3] ? atof(row[3]) : 0.0;
                    resMap[rid] = rdate;
                    priceMap[rid] = sur;
                    cout << "  [ID: " << rid << "] Date: " << rdate << " (" << sess << ") - Table Fee: RM " << sur << endl;
                }
                mysql_free_result(resFut);
                cout << "  " << string(50, '-') << endl;

                int linkID = InputValidator::getInt("  Enter Reservation ID to link (0 for Takeout/Walk-in): ");
                if (linkID > 0 && resMap.find(linkID) != resMap.end()) {
                    preOrderDate = resMap[linkID];
                    tableSurcharge = priceMap[linkID];
                    orderType = "Dine-in (Pre-order)";
                    cout << "  [Success] Linked to Reservation #" << linkID << ". Table Fee RM " << tableSurcharge << " added." << endl;
                    linked = true;
                }
            }
            else if (resFut) {
                mysql_free_result(resFut);
            }

            // 2. Check for Today's Active Reservation (If not linked)
            if (!linked) {
                stringstream chkRes;
                chkRes << "SELECT t.surcharge, t.table_id FROM reservations r "
                    << "JOIN tables t ON r.table_id = t.table_id "
                    << "WHERE r.user_id=" << GlobalSession::currentUser->getUserID()
                    << " AND r.res_date='" << today << "' AND r.status IN ('Confirmed', 'Checked-in')";

                MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(chkRes.str());
                if (res && mysql_num_rows(res) > 0) {
                    MYSQL_ROW row = mysql_fetch_row(res);
                    tableSurcharge = row[0] ? atof(row[0]) : 0.0;
                    cout << "  [System] Linked to active Table #" << row[1] << ". Table Fee RM " << tableSurcharge << " added." << endl;
                    orderType = "Dine-in";
                    mysql_free_result(res);
                }
                else {
                    cout << "  [System] No active table found. Processing as Takeout (No Surcharge)." << endl;
                    orderType = "Takeaway";
                }
            }
        }

        // --- STAFF LOGIC ---
        if (preOrderDate.empty() && GlobalSession::currentUser->isStaff()) {
            cout << "\n  [Select Order Type]" << endl;
            cout << "  1. Dine-in (Assign Table)\n  2. Takeaway" << endl;
            int type;
            while (true) {
                type = InputValidator::getInt("  Choice: ");
                if (type == 1 || type == 2) break;
                cout << "  [Error] Invalid choice." << endl;
            }

            if (type == 1) { // Dine-in
                orderType = "Dine-in";
                time_t now = time(0);
                struct tm tstruct = *localtime(&now);
                char buf[12];
                strftime(buf, sizeof(buf), "%Y-%m-%d", &tstruct);
                string today(buf);
                int currentHour = tstruct.tm_hour;
                InputValidator::printSubHeader("TABLE ASSIGNMENT");
                int session = 1;
                string sessionName = "Morning (8am-12pm)";
                if (currentHour >= 12 && currentHour < 17) { session = 2; sessionName = "Afternoon (12pm-5pm)"; }
                else if (currentHour >= 17) { session = 3; sessionName = "Night (5pm-10pm)"; }
                cout << "  [Time Log] Check-in at " << currentHour << ":" << setfill('0') << setw(2) << tstruct.tm_min << setfill(' ') << endl;
                cout << "  [System] Auto-mapped to: " << sessionName << endl;

                int pax = InputValidator::getInt("  Pax Count: ");
                // Fetch Surcharge in Table Selection
                stringstream q;
                q << "SELECT table_id, type, capacity, surcharge FROM tables WHERE capacity >= " << pax
                    << " AND table_id NOT IN (SELECT table_id FROM reservations WHERE res_date='" << today << "' AND session_slot=" << session << " AND status!='Cancelled')";

                MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(q.str());
                if (!res || mysql_num_rows(res) == 0) {
                    cout << "  [Error] No tables available. Switching to Takeout." << endl;
                    orderType = "Takeaway";
                    if (res) mysql_free_result(res);
                }
                else {
                    cout << "\n  Available Tables:" << endl;
                    MYSQL_ROW row;
                    map<int, double> availableTables;
                    while ((row = mysql_fetch_row(res))) {
                        int tid = atoi(row[0]);
                        double sur = row[3] ? atof(row[3]) : 0.0;
                        availableTables[tid] = sur;
                        cout << "  [" << tid << "] " << row[1] << " (Fee: RM" << sur << ") " << endl;
                    }
                    mysql_free_result(res);

                    int tid = InputValidator::getInt("\n  Assign Table ID: ");
                    if (availableTables.find(tid) != availableTables.end()) {
                        tableSurcharge = availableTables[tid];
                        stringstream ins;
                        ins << "INSERT INTO reservations (user_id, table_id, pax, res_date, session_slot, status) VALUES ("
                            << GlobalSession::currentUser->getUserID() << "," << tid << "," << pax << ",'" << today << "'," << session << ", 'Checked-in')";
                        DatabaseManager::getInstance()->executeQuery(ins.str());
                        cout << "  [Success] Table " << tid << " assigned. Fee: RM " << tableSurcharge << endl;
                    }
                    else {
                        cout << "  [Error] Invalid Table ID selected. No table assigned." << endl;
                        orderType = "Takeaway";
                    }
                }
            }
            else {
                orderType = "Takeaway";
            }
        }

        menuCtrl.viewMenu(false, false);

        while (ordering) {
            cout << "\n  [Cart: " << cart.size() << " items]  (Enter 0 to Checkout, -1 to Cancel)" << endl;
            int choice = InputValidator::getInt("  Enter Menu ID: ");
            if (choice == -1) return;
            if (choice == 0) {
                if (cart.empty()) { cout << "  [Error] Empty Cart." << endl; InputValidator::pause(); continue; }
                ordering = false;
            }
            else {
                stringstream ss; ss << "SELECT name, price FROM menu WHERE menu_id=" << choice << " AND is_active=1";
                MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(ss.str());
                if (res && mysql_num_rows(res) > 0) {
                    MYSQL_ROW row = mysql_fetch_row(res);
                    int qty = InputValidator::getInt("  Quantity: ");
                    if (qty > 0) {
                        cart.push_back(make_tuple(choice, string(row[0]), atof(row[1]), qty));
                        cout << "  > Added: " << row[0] << endl;
                    }
                }
                if (res) mysql_free_result(res);
            }
        }

        InputValidator::printHeader("CHECKOUT SUMMARY");
        double grandTotal = 0;
        for (const auto& item : cart) {
            double total = get<2>(item) * get<3>(item);
            grandTotal += total;
            cout << "  " << left << setw(20) << get<1>(item) << " x" << setw(5) << get<3>(item) << " = RM " << fixed << setprecision(2) << total << endl;
        }

        if (tableSurcharge > 0) {
            grandTotal += tableSurcharge;
            cout << "  " << left << setw(20) << "Table Surcharge" << "     " << setw(5) << "-" << " = RM " << fixed << setprecision(2) << tableSurcharge << endl;
        }

        cout << "\n  " << string(40, '-') << endl;
        string promo = InputValidator::getString("  Promo Code (Enter to skip): ", 0);
        double discount = 0.0;
        bool promoValid = false;

        if (!promo.empty()) {
            stringstream chkUsage;
            chkUsage << "SELECT id FROM user_promos WHERE user_id=" << GlobalSession::currentUser->getUserID()
                << " AND promo_code='" << promo << "'";
            MYSQL_RES* resUsage = DatabaseManager::getInstance()->fetchResult(chkUsage.str());

            if (resUsage && mysql_num_rows(resUsage) > 0) {
                cout << "  [!] Code '" << promo << "' has already been used." << endl;
                mysql_free_result(resUsage);
            }
            else {
                if (resUsage) mysql_free_result(resUsage);

                if (promo == "WELCOME10") {
                    discount = grandTotal * 0.10;
                    cout << "  [Success] 10% Discount Applied!" << endl;
                    promoValid = true;
                }
                else if (promo == "VIP20") {
                    discount = grandTotal * 0.20;
                    cout << "  [Success] 20% VIP Discount Applied!" << endl;
                    promoValid = true;
                }
                else if (promo == "OPENING5") {
                    discount = 5.00;
                    cout << "  [Success] RM 5.00 Off Applied!" << endl;
                    promoValid = true;
                }
                else {
                    cout << "  [Error] Invalid code." << endl;
                }
            }
        }

        grandTotal -= discount;
        if (grandTotal < 0) grandTotal = 0;

        cout << "  " << string(40, '=') << endl;
        if (discount > 0) cout << "  DISCOUNT:          -RM " << discount << endl;
        cout << "  FINAL TOTAL:        RM " << grandTotal << endl;
        cout << "  " << string(40, '=') << endl;

        if (InputValidator::getString("\n  Confirm Payment (y/n): ") == "y") {
            for (const auto& item : cart) {
                stringstream ss;
                if (preOrderDate.empty())
                    ss << "INSERT INTO orders (user_id, menu_id, qty, total_price, order_type) VALUES (" << GlobalSession::currentUser->getUserID() << "," << get<0>(item) << "," << get<3>(item) << "," << (get<2>(item) * get<3>(item)) << ", '" << orderType << "')";
                else
                    ss << "INSERT INTO orders (user_id, menu_id, qty, total_price, order_date, order_type) VALUES (" << GlobalSession::currentUser->getUserID() << "," << get<0>(item) << "," << get<3>(item) << "," << (get<2>(item) * get<3>(item)) << ", '" << preOrderDate << " 12:00:00', 'Pre-order')";

                DatabaseManager::getInstance()->executeQuery(ss.str());
                DatabaseManager::getInstance()->executeQuery("UPDATE menu SET stock = stock - " + to_string(get<3>(item)) + " WHERE menu_id=" + to_string(get<0>(item)));
            }

            if (GlobalSession::currentUser->isCustomer()) {
                DatabaseManager::getInstance()->executeQuery("UPDATE users SET points = points + " + to_string((int)grandTotal) + " WHERE user_id=" + to_string(GlobalSession::currentUser->getUserID()));
                GlobalSession::currentUser->addPoints((int)grandTotal);
                cout << "  [Loyalty] You earned " << (int)grandTotal << " points!" << endl;
            }

            if (promoValid) {
                stringstream psql;
                psql << "INSERT INTO user_promos (user_id, promo_code) VALUES (" << GlobalSession::currentUser->getUserID() << ", '" << promo << "')";
                DatabaseManager::getInstance()->executeQuery(psql.str());
            }

            cout << "\n  [Success] Order Processed!" << endl;
            generateReceipt(cart, grandTotal, preOrderDate, discount, tableSurcharge);
        }
        InputValidator::pause();
    }

    void redeemPoints(string preOrderDate = "") {
        InputValidator::printHeader("REWARDS REDEMPTION");
        int currentPoints = GlobalSession::currentUser->getPoints();
        cout << "  YOUR BALANCE: " << currentPoints << " Points" << endl;
        cout << "  (Conversion: Price x 10 = Points Needed)" << endl;
        cout << "  " << string(60, '-') << endl;
        stringstream ss; ss << "SELECT menu_id, name, price FROM menu WHERE is_active=1";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(ss.str());
        cout << "  " << left << setw(5) << "ID" << setw(25) << "Item" << setw(10) << "Points" << endl;
        cout << "  " << string(60, '-') << endl;
        if (res) {
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                double price = atof(row[2]);
                int pointsNeeded = (int)(price * 10);
                cout << "  " << left << setw(5) << row[0] << setw(25) << row[1] << setw(10) << pointsNeeded << endl;
            }
            mysql_free_result(res);
        }
        int choice = InputValidator::getInt("\n  Enter Menu ID to Redeem (0 to cancel): ");
        if (choice == 0) return;
        stringstream q; q << "SELECT name, price FROM menu WHERE menu_id=" << choice << " AND is_active=1";
        res = DatabaseManager::getInstance()->fetchResult(q.str());
        if (res && mysql_num_rows(res) > 0) {
            MYSQL_ROW row = mysql_fetch_row(res);
            string name = row[0];
            int cost = (int)(atof(row[1]) * 10);
            if (currentPoints >= cost) {
                if (InputValidator::getString("  Redeem '" + name + "' for " + to_string(cost) + " points? (y/n): ") == "y") {
                    DatabaseManager::getInstance()->executeQuery("UPDATE users SET points = points - " + to_string(cost) + " WHERE user_id=" + to_string(GlobalSession::currentUser->getUserID()));
                    GlobalSession::currentUser->addPoints(-cost);
                    stringstream ins;
                    if (preOrderDate.empty()) {
                        ins << "INSERT INTO orders (user_id, menu_id, qty, total_price, order_type) VALUES (" << GlobalSession::currentUser->getUserID() << "," << choice << ", 1, 0.00, 'Redemption')";
                    }
                    else {
                        ins << "INSERT INTO orders (user_id, menu_id, qty, total_price, order_date, order_type) VALUES (" << GlobalSession::currentUser->getUserID() << "," << choice << ", 1, 0.00, '" << preOrderDate << " 12:00:00', 'Pre-order')";
                    }
                    DatabaseManager::getInstance()->executeQuery(ins.str());
                    DatabaseManager::getInstance()->executeQuery("UPDATE menu SET stock = stock - 1 WHERE menu_id=" + to_string(choice));
                    cout << "  [Success] Redeemed: " << name << endl;
                }
            }
            else {
                cout << "  [Error] Insufficient points. You need " << (cost - currentPoints) << " more." << endl;
            }
            mysql_free_result(res);
        }
        else {
            cout << "  [Error] Invalid Menu ID." << endl;
            if (res) mysql_free_result(res);
        }
        InputValidator::pause();
    }
};

class ReservationController {
public:
    void autoCancelExpiredReservations() {
        InputValidator::printHeader("SYSTEM CLEANUP");
        time_t now = time(0);
        struct tm tstruct = *localtime(&now);
        char buf[12];
        strftime(buf, sizeof(buf), "%Y-%m-%d", &tstruct);
        string currentDate(buf);
        cout << "  Checking for expired reservations (Before " << currentDate << ")..." << endl;
        stringstream countQ;
        countQ << "SELECT COUNT(*) FROM reservations WHERE res_date < '" << currentDate << "' AND status='Confirmed'";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(countQ.str());
        int found = 0;
        if (res) {
            MYSQL_ROW row = mysql_fetch_row(res);
            found = atoi(row[0]);
            mysql_free_result(res);
        }
        if (found > 0) {
            cout << "  [Found] " << found << " expired reservations." << endl;
            cout << "  [Action] Cancelling..." << endl;
            stringstream updateQ;
            updateQ << "UPDATE reservations SET status='Cancelled' WHERE res_date < '" << currentDate << "' AND status='Confirmed'";
            DatabaseManager::getInstance()->executeQuery(updateQ.str());
            cout << "  [Success] Cleanup Complete." << endl;
        }
        else {
            cout << "  [Result] No expired reservations found." << endl;
        }
        InputValidator::pause();
    }

    void bookTable() {
        InputValidator::printHeader("BOOK A TABLE");
        time_t now = time(0);
        struct tm tstruct = *localtime(&now);
        char buf[12];
        strftime(buf, sizeof(buf), "%Y-%m-%d", &tstruct);
        string currentDate(buf);
        int currentHour = tstruct.tm_hour;
        string date;
        while (true) {
            date = InputValidator::getString("  Date (YYYY-MM-DD): ");
            if (date.length() == 10 && date >= currentDate) break;
            cout << "  [Error] Invalid date. Must be today or future." << endl;
        }
        cout << "\n  [Select Session]" << endl;
        cout << "  1. Morning (8am - 12pm)\n  2. Afternoon (12pm - 5pm)\n  3. Night (5pm - 10pm)" << endl;
        int session;
        while (true) {
            session = InputValidator::getInt("  Choice: ");
            bool isPassed = false;
            if (date == currentDate) {
                if (session == 1 && currentHour >= 12) isPassed = true;
                if (session == 2 && currentHour >= 17) isPassed = true;
                if (session == 3 && currentHour >= 22) isPassed = true;
            }
            if (isPassed) {
                cout << "  [!] That session has passed for today." << endl;
            }
            else if (session < 1 || session > 3) {
                cout << "  [!] Invalid Session." << endl;
            }
            else { break; }
        }
        int pax = InputValidator::getInt("  Number of Guests (Pax): ");
        stringstream q;
        q << "SELECT table_id, type, capacity FROM tables WHERE capacity >= " << pax
            << " AND table_id NOT IN (SELECT table_id FROM reservations WHERE res_date='" << date << "' AND session_slot=" << session << " AND status!='Cancelled')";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(q.str());
        if (!res || mysql_num_rows(res) == 0) { cout << "  [Sorry] No tables available for this slot." << endl; InputValidator::pause(); return; }

        cout << "\n  Available Tables:" << endl;
        MYSQL_ROW row;
        while ((row = mysql_fetch_row(res))) cout << "  - ID: " << row[0] << " (" << row[1] << ") Fits: " << row[2] << endl;
        mysql_free_result(res);
        int tid = InputValidator::getInt("  Enter Table ID to book: ");
        stringstream ins; ins << "INSERT INTO reservations (user_id, table_id, pax, res_date, session_slot) VALUES (" << GlobalSession::currentUser->getUserID() << "," << tid << "," << pax << ",'" << date << "'," << session << ")";
        if (DatabaseManager::getInstance()->executeQuery(ins.str())) {
            cout << "\n  [Success] Booking Confirmed!" << endl;
            OrderController oc;
            if (InputValidator::getString("\n  Pre-order food now? (y/n): ") == "y") {
                oc.placeOrder(date);
            }
            if (GlobalSession::currentUser->getPoints() > 0) {
                if (InputValidator::getString("  Redeem points for a free item? (y/n): ") == "y") {
                    oc.redeemPoints(date);
                }
            }
        }
        InputValidator::pause();
    }

    void viewMyReservations() {
        InputValidator::printHeader("MY RESERVATIONS");
        time_t now = time(0);
        struct tm tstruct = *localtime(&now);
        char buf[12];
        strftime(buf, sizeof(buf), "%Y-%m-%d", &tstruct);
        string currentDate(buf);
        stringstream ss;
        ss << "SELECT r.res_id, r.res_date, r.session_slot, t.type, r.status FROM reservations r "
            << "JOIN tables t ON r.table_id = t.table_id WHERE r.user_id=" << GlobalSession::currentUser->getUserID()
            << " AND r.status != 'Cancelled' ORDER BY r.res_date DESC";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(ss.str());
        if (res && mysql_num_rows(res) > 0) {
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                string resDate = row[1];
                string status = row[4];
                int slotID = atoi(row[2]);
                string slot = "Morning";
                if (slotID == 2) slot = "Afternoon";
                if (slotID == 3) slot = "Night";
                string tag = (resDate >= currentDate) ? "[UPCOMING]" : "[COMPLETED]";
                cout << "  " << string(60, '-') << endl;
                cout << "  " << tag << " Date: " << resDate << " | " << slot << " | ID: " << row[0] << endl;
                cout << "  Status: " << status << " | Table Type: " << row[3] << endl;
                stringstream oss;
                oss << "SELECT m.name, o.qty, o.total_price FROM orders o JOIN menu m ON o.menu_id=m.menu_id "
                    << "WHERE o.user_id=" << GlobalSession::currentUser->getUserID() << " AND DATE(o.order_date)='" << resDate << "'";
                MYSQL_RES* ores = DatabaseManager::getInstance()->fetchResult(oss.str());
                if (ores) {
                    if (mysql_num_rows(ores) > 0) {
                        cout << "  > Pre-ordered Food:" << endl;
                        MYSQL_ROW orow;
                        while ((orow = mysql_fetch_row(ores))) {
                            cout << "    - " << orow[0] << " x" << orow[1] << " (RM " << orow[2] << ")" << endl;
                        }
                    }
                    mysql_free_result(ores);
                }
            }
        }
        else {
            cout << "  No active reservations found." << endl;
        }
        if (res) mysql_free_result(res);
        InputValidator::pause();
    }

    void cancelReservation() {
        viewMyReservations();
        int id = InputValidator::getInt("\n  Enter Booking ID to Cancel (0 to exit): ");
        if (id > 0) DatabaseManager::getInstance()->executeQuery("UPDATE reservations SET status='Cancelled' WHERE res_id=" + to_string(id));
        InputValidator::pause();
    }

    void viewAllReservations() {
        InputValidator::printHeader("RESERVATION MANAGER");
        stringstream ss;
        ss << "SELECT r.res_id, u.full_name, r.res_date, r.session_slot, r.status FROM reservations r JOIN users u ON r.user_id=u.user_id WHERE r.status NOT IN ('Completed', 'Cancelled') ORDER BY r.res_date ASC";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(ss.str());
        if (res && mysql_num_rows(res) > 0) {
            cout << "  " << left << setw(5) << "ID" << setw(20) << "Customer Name" << setw(15) << "Date" << setw(15) << "Session" << "Status" << endl;
            cout << "  " << string(75, '-') << endl;
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                int slotID = atoi(row[3]);
                string slot = "Morning";
                if (slotID == 2) slot = "Afternoon";
                if (slotID == 3) slot = "Night";
                cout << "  " << left << setw(5) << row[0] << setw(20) << row[1] << setw(15) << row[2] << setw(15) << slot << row[4] << endl;
            }
            mysql_free_result(res);
        }
        else {
            cout << "  [System] No active reservations found." << endl;
            if (res) mysql_free_result(res);
        }
        if (InputValidator::getString("\n  Update a status? (y/n): ") == "y") {
            int id = InputValidator::getInt("  Enter ID: ");
            int s = InputValidator::getInt("  1. Check-in  2. Complete: ");
            string status = (s == 1) ? "Checked-in" : "Completed";
            DatabaseManager::getInstance()->executeQuery("UPDATE reservations SET status='" + status + "' WHERE res_id=" + to_string(id));
            cout << "  [Success] Status Updated." << endl;
        }
        InputValidator::pause();
    }

    void searchCustomerHistory() {
        InputValidator::printHeader("CUSTOMER LOOKUP");
        string name = InputValidator::getString("  Search Name: ");
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult("SELECT user_id, full_name FROM users WHERE role='customer' AND full_name LIKE '%" + name + "%'");
        if (res) {
            if (mysql_num_rows(res) == 0) {
                cout << "  [System] No customers found." << endl;
                mysql_free_result(res);
                InputValidator::pause();
                return;
            }
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) cout << "  - ID: " << row[0] << " | Name: " << row[1] << endl;
            mysql_free_result(res);
        }
        int id = InputValidator::getInt("\n  Enter ID to View Details (0 to cancel): ");
        if (id == 0) return;

        cout << "\n  === HISTORY RECORD ===" << endl;
        stringstream ss;
        ss << "SELECT o.order_date, m.name, o.qty, o.total_price FROM orders o JOIN menu m ON o.menu_id = m.menu_id WHERE o.user_id=" << id << " ORDER BY o.order_date DESC";
        MYSQL_RES* o_res = DatabaseManager::getInstance()->fetchResult(ss.str());
        if (o_res) {
            if (mysql_num_rows(o_res) > 0) {
                MYSQL_ROW row;
                string currentDate = "";
                while ((row = mysql_fetch_row(o_res))) {
                    string rowDate = row[0] ? row[0] : "Unknown";
                    if (rowDate != currentDate) {
                        cout << "\n  [ " << rowDate << " ]" << endl;
                        currentDate = rowDate;
                    }
                    cout << "    * " << left << setw(20) << row[1] << " x" << row[2] << " (RM " << row[3] << ")" << endl;
                }
            }
            else { cout << "  No previous orders found." << endl; }
            mysql_free_result(o_res);
        }
        InputValidator::pause();
    }
};


class ReportController {
private:
    string fmtMoney(double amount) {
        stringstream ss;
        ss << "RM " << fixed << setprecision(2) << amount;
        return ss.str();
    }
    string fmtPct(double part, double total) {
        if (total == 0) return "0.0%";
        stringstream ss;
        ss << fixed << setprecision(1) << (part / total) * 100.0 << "%";
        return ss.str();
    }

public:
    void generateSalesTable() {
        InputValidator::printHeader("INVENTORY SALES REPORT");
        int m = InputValidator::getInt("  Month (1-12): ");
        int y = InputValidator::getInt("  Year (e.g., 2026): ");
        stringstream ss;
        ss << "SELECT m.menu_id, m.name, SUM(o.qty) AS Sold, m.stock AS CurrentStock FROM orders o JOIN menu m ON o.menu_id = m.menu_id WHERE MONTH(o.order_date) = " << m << " AND YEAR(o.order_date) = " << y << " GROUP BY m.menu_id";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(ss.str());

        cout << "\n  .-----------------------------------------------------------." << endl;
        cout << "  | ID  | ITEM NAME                  | SOLD | STOCK | STATUS    |" << endl;
        cout << "  |-----|----------------------------|------|-------|-----------|" << endl;
        if (res) {
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                int stock = atoi(row[3]);
                string status = (stock < 5) ? "LOW (!)" : "OK";
                cout << "  | " << left << setw(4) << row[0] << "| " << setw(27) << row[1] << "| " << setw(5) << row[2] << "| " << setw(6) << row[3] << "| " << setw(10) << status << "|" << endl;
            }
            mysql_free_result(res);
        }
        cout << "  '-----'----------------------------'------'-------'-----------'" << endl;
        InputValidator::pause();
    }

    void generateSalesSummary() {
        InputValidator::printHeader("PROFIT & LOSS STATEMENT");
        int m = InputValidator::getInt("  Month (1-12): ");
        int y = InputValidator::getInt("  Year (e.g., 2026): ");
        stringstream ss;
        ss << "SELECT SUM(total_price) FROM orders WHERE MONTH(order_date) = " << m << " AND YEAR(order_date) = " << y;
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(ss.str());
        if (res) {
            MYSQL_ROW row = mysql_fetch_row(res);
            if (row[0]) {
                double revenue = atof(row[0]);
                double cost = revenue * 0.40;
                double profit = revenue - cost;
                double tax = revenue * 0.06;
                cout << "\n  $$ FINANCIAL STATEMENT FOR " << m << "/" << y << " $$" << endl;
                cout << "  " << string(40, '=') << endl;
                cout << "   REVENUE STREAMS" << endl;
                cout << "   (+) Gross Sales:           RM " << right << setw(10) << fixed << setprecision(2) << revenue << endl;
                cout << "  " << string(40, '-') << endl;
                cout << "   EXPENSES (ESTIMATED)" << endl;
                cout << "   (-) Food Cost (40%):       RM " << right << setw(10) << cost << endl;
                cout << "   (-) SST Tax (6%):          RM " << right << setw(10) << tax << endl;
                cout << "  " << string(40, '=') << endl;
                cout << "   NET PROFIT ESTIMATE:       RM " << right << setw(10) << (profit - tax) << endl;
                cout << "  " << string(40, '=') << endl;
            }
            else { cout << "\n  [System] No financial data available." << endl; }
            mysql_free_result(res);
        }
        InputValidator::pause();
    }

    void generateTextBarChart() {
        InputValidator::printHeader("6-MONTH REVENUE HISTORY");
        string q = "SELECT DATE_FORMAT(order_date, '%Y-%m') AS Mth, SUM(total_price) FROM orders GROUP BY Mth ORDER BY order_date DESC LIMIT 6";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(q);
        cout << "\n  (Scale: Each block [] = RM 200)" << endl;
        cout << "  ____________________________________________________" << endl;
        if (res) {
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                string month = row[0];
                double total = atof(row[1]);
                int blocks = (int)(total / 200);
                if (blocks > 30) blocks = 30;
                cout << "\n  " << month << " | ";
                for (int i = 0; i < blocks; i++) cout << "[]";
                cout << " RM " << (int)total;
            }
            mysql_free_result(res);
        }
        cout << "\n  ____________________________________________________" << endl;
        InputValidator::pause();
    }

    void generateSalesGraphSummary() {
        InputValidator::printHeader("MONTHLY GROWTH INDICATORS");
        string q = "SELECT DATE_FORMAT(order_date, '%Y-%m') AS Mth, SUM(total_price) FROM orders GROUP BY Mth ORDER BY order_date";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(q);
        double prev = 0.0;
        cout << "\n  PERIOD      | REVENUE        | GROWTH STATUS" << endl;
        cout << "  ------------+----------------+----------------" << endl;
        if (res) {
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                string month = row[0];
                double curr = atof(row[1]);
                cout << "  " << month << "     | RM " << left << setw(10) << fixed << setprecision(2) << curr << " | ";
                if (prev > 0) {
                    double change = ((curr - prev) / prev) * 100.0;
                    if (change > 0) cout << "(^) UP " << change << "%";
                    else if (change < 0) cout << "(v) DOWN " << abs(change) << "%";
                    else cout << "(-) NO CHANGE";
                }
                else { cout << "---"; }
                cout << endl;
                prev = curr;
            }
            mysql_free_result(res);
        }
        InputValidator::pause();
    }

    void generateLoyaltyReport() {
        InputValidator::printHeader("VIP HALL OF FAME");
        string q = "SELECT full_name, points FROM users WHERE role='customer' ORDER BY points DESC LIMIT 5";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(q);
        if (res) {
            MYSQL_ROW row;
            int rank = 1;
            cout << endl;
            while ((row = mysql_fetch_row(res))) {
                int pts = atoi(row[1]);
                string medal = (rank == 1) ? "GOLD" : ((rank == 2) ? "SILVER" : "BRONZE");
                if (rank > 3) medal = "HONOR";
                cout << "  [" << rank++ << "] " << left << setw(20) << row[0] << " >> " << pts << " pts (" << medal << ")" << endl;
                cout << "  .................................................." << endl;
            }
            mysql_free_result(res);
        }
        InputValidator::pause();
    }

    void generatePopularityChart() {
        InputValidator::printHeader("SALES BY CATEGORY SHARE");
        string qCat = "SELECT m.category, SUM(o.total_price) as CatSales FROM orders o JOIN menu m ON o.menu_id=m.menu_id GROUP BY m.category ORDER BY CatSales DESC";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(qCat);
        string qTotal = "SELECT SUM(total_price) FROM orders";
        MYSQL_RES* tRes = DatabaseManager::getInstance()->fetchResult(qTotal);
        double grandTotal = 1.0;
        if (tRes) { MYSQL_ROW r = mysql_fetch_row(tRes); if (r[0]) grandTotal = atof(r[0]); mysql_free_result(tRes); }
        cout << endl;
        if (res) {
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                string cat = row[0] ? row[0] : "Misc";
                double sales = atof(row[1]);
                double percent = (sales / grandTotal) * 100.0;
                int hashes = (int)(percent / 5);
                cout << "  " << left << setw(15) << cat << " : ";
                cout << "[";
                for (int i = 0; i < hashes; i++) cout << "#";
                for (int i = hashes; i < 20; i++) cout << ".";
                cout << "] " << fixed << setprecision(1) << percent << "%" << endl;
            }
            mysql_free_result(res);
        }
        InputValidator::pause();
    }

    void generateExecutiveReport() {
        InputValidator::printHeader("EXECUTIVE DASHBOARD");
        int m = InputValidator::getInt("  Month (1-12): ");
        int y = InputValidator::getInt("  Year (e.g., 2026): ");
        string q1 = "SELECT COUNT(*) FROM reservations WHERE MONTH(res_date)=" + to_string(m) + " AND YEAR(res_date)=" + to_string(y);
        MYSQL_RES* res1 = DatabaseManager::getInstance()->fetchResult(q1);
        int totalBookings = 0;
        if (res1) { MYSQL_ROW row = mysql_fetch_row(res1); totalBookings = atoi(row[0]); mysql_free_result(res1); }
        string q3 = "SELECT COUNT(*) FROM reservations WHERE MONTH(res_date)=" + to_string(m) + " AND YEAR(res_date)=" + to_string(y) + " AND status='Cancelled'";
        MYSQL_RES* res3 = DatabaseManager::getInstance()->fetchResult(q3);
        int cancelled = 0;
        if (res3) { MYSQL_ROW row = mysql_fetch_row(res3); cancelled = atoi(row[0]); mysql_free_result(res3); }
        stringstream ssSales;
        ssSales << "SELECT COUNT(*), SUM(total_price) FROM orders WHERE MONTH(order_date)=" << m << " AND YEAR(order_date)=" << y;
        MYSQL_RES* res5 = DatabaseManager::getInstance()->fetchResult(ssSales.str());
        int totalOrders = 0; double totalRev = 0.0;
        if (res5) { MYSQL_ROW row = mysql_fetch_row(res5); if (row[0]) totalOrders = atoi(row[0]); if (row[1]) totalRev = atof(row[1]); mysql_free_result(res5); }
        double aov = (totalOrders > 0) ? (totalRev / totalOrders) : 0.0;
        stringstream ssPopM;
        ssPopM << "SELECT m.name FROM orders o JOIN menu m ON o.menu_id=m.menu_id WHERE MONTH(o.order_date)=" << m << " AND YEAR(o.order_date)=" << y << " GROUP BY o.menu_id ORDER BY SUM(o.qty) DESC LIMIT 1";
        MYSQL_RES* resPopM = DatabaseManager::getInstance()->fetchResult(ssPopM.str());
        string topItem = "N/A";
        if (resPopM && mysql_num_rows(resPopM) > 0) { MYSQL_ROW row = mysql_fetch_row(resPopM); topItem = row[0]; }
        if (resPopM) mysql_free_result(resPopM);

        cout << "\n  ======================================================" << endl;
        cout << "  ||             MONTHLY SNAPSHOT: " << m << "/" << y << "              ||" << endl;
        cout << "  ======================================================" << endl;
        cout << "  |  REVENUE GENERATED       |  TOTAL ORDERS            |" << endl;
        cout << "  |  RM " << left << setw(20) << fixed << setprecision(2) << totalRev << "|  " << setw(22) << totalOrders << "|" << endl;
        cout << "  |--------------------------+--------------------------|" << endl;
        cout << "  |  TOTAL BOOKINGS          |  CANCELLATION RATE       |" << endl;
        double cxRate = (totalBookings > 0) ? ((double)cancelled / totalBookings) * 100 : 0.0;
        cout << "  |  " << left << setw(24) << totalBookings << "|  " << fixed << setprecision(1) << cxRate << "% (" << cancelled << " cancelled)     |" << endl;
        cout << "  |--------------------------+--------------------------|" << endl;
        cout << "  |  AVG ORDER VALUE         |  TOP SELLING ITEM        |" << endl;
        cout << "  |  RM " << left << setw(20) << aov << "|  " << setw(22) << topItem.substr(0, 22) << "|" << endl;
        cout << "  ======================================================" << endl;
        InputValidator::pause();
    }

    void generateComprehensiveReport() {
        InputValidator::printHeader("EXPORT REPORT");
        int m = InputValidator::getInt("  Enter Month (1-12): ");
        int y = InputValidator::getInt("  Enter Year (e.g., 2026): ");
        cout << "\n  [System] Aggregating data across all modules..." << endl;
        stringstream qBook;
        qBook << "SELECT COUNT(*), SUM(CASE WHEN status='Cancelled' THEN 1 ELSE 0 END), SUM(CASE WHEN status IN ('Confirmed','Checked-in','Completed') THEN 1 ELSE 0 END), COUNT(DISTINCT user_id) FROM reservations WHERE MONTH(res_date)=" << m << " AND YEAR(res_date)=" << y;
        int totalBook = 0, totalCancel = 0, totalConfirm = 0, totalCust = 0;
        MYSQL_RES* res1 = DatabaseManager::getInstance()->fetchResult(qBook.str());
        if (res1) {
            MYSQL_ROW r = mysql_fetch_row(res1);
            if (r) { totalBook = r[0] ? atoi(r[0]) : 0; totalCancel = r[1] ? atoi(r[1]) : 0; totalConfirm = r[2] ? atoi(r[2]) : 0; totalCust = r[3] ? atoi(r[3]) : 0; }
            mysql_free_result(res1);
        }
        stringstream qSale;
        qSale << "SELECT COUNT(*), SUM(total_price) FROM orders WHERE MONTH(order_date)=" << m << " AND YEAR(order_date)=" << y;
        int totalOrders = 0; double totalRev = 0.0;
        MYSQL_RES* res2 = DatabaseManager::getInstance()->fetchResult(qSale.str());
        if (res2) {
            MYSQL_ROW r = mysql_fetch_row(res2);
            if (r) { totalOrders = r[0] ? atoi(r[0]) : 0; totalRev = r[1] ? atof(r[1]) : 0.0; }
            mysql_free_result(res2);
        }
        stringstream qStaff;
        qStaff << "SELECT COUNT(*) FROM orders o JOIN users u ON o.user_id = u.user_id WHERE u.role='staff' AND MONTH(o.order_date)=" << m << " AND YEAR(o.order_date)=" << y;
        int staffOrders = 0;
        MYSQL_RES* res3 = DatabaseManager::getInstance()->fetchResult(qStaff.str());
        if (res3) { MYSQL_ROW r = mysql_fetch_row(res3); if (r) staffOrders = atoi(r[0]); mysql_free_result(res3); }
        int custOrders = totalOrders - staffOrders;
        string popMonth = "None";
        string popWeek = "None";
        stringstream qPm; qPm << "SELECT m.name FROM orders o JOIN menu m ON o.menu_id=m.menu_id WHERE MONTH(o.order_date)=" << m << " AND YEAR(o.order_date)=" << y << " GROUP BY m.menu_id ORDER BY SUM(o.qty) DESC LIMIT 1";
        MYSQL_RES* res4 = DatabaseManager::getInstance()->fetchResult(qPm.str());
        if (res4) { MYSQL_ROW r = mysql_fetch_row(res4); if (r) popMonth = r[0]; mysql_free_result(res4); }
        string qPw = "SELECT m.name FROM orders o JOIN menu m ON o.menu_id=m.menu_id WHERE o.order_date >= DATE_SUB(NOW(), INTERVAL 7 DAY) GROUP BY m.menu_id ORDER BY SUM(o.qty) DESC LIMIT 1";
        MYSQL_RES* res5 = DatabaseManager::getInstance()->fetchResult(qPw);
        if (res5) { MYSQL_ROW r = mysql_fetch_row(res5); if (r) popWeek = r[0]; mysql_free_result(res5); }
        stringstream qPeak;
        qPeak << "SELECT HOUR(order_date) as Hr, COUNT(*) as Cnt FROM orders WHERE MONTH(order_date)=" << m << " AND YEAR(order_date)=" << y << " GROUP BY Hr";
        MYSQL_RES* res6 = DatabaseManager::getInstance()->fetchResult(qPeak.str());
        int morn = 0, aft = 0, night = 0;
        if (res6) {
            MYSQL_ROW r;
            while ((r = mysql_fetch_row(res6))) {
                int h = atoi(r[0]);
                int c = atoi(r[1]);
                if (h >= 8 && h < 12) morn += c; else if (h >= 12 && h < 17) aft += c; else if (h >= 17) night += c;
            }
            mysql_free_result(res6);
        }
        string peakSession = "Balanced";
        if (morn > aft && morn > night) peakSession = "Morning Breakfast";
        else if (aft > morn && aft > night) peakSession = "Afternoon Lunch";
        else if (night > morn && night > aft) peakSession = "Dinner Service";

        stringstream rpt;
        rpt << "==============================================================\n";
        rpt << "     RASAYANG RESTAURANT - MONTHLY OPERATIONS REPORT          \n";
        rpt << "==============================================================\n";
        rpt << " REPORT PERIOD: " << m << "/" << y << "\n";
        rpt << " GENERATED ON : " << time(0) << " (Unix Timestamp)\n";
        rpt << "--------------------------------------------------------------\n\n";
        rpt << "[1] RESERVATION & BOOKING HEALTH\n";
        rpt << "    Total Bookings Received : " << totalBook << "\n";
        rpt << "    Confirmed Visits        : " << totalConfirm << "\n";
        rpt << "    Total Cancellations     : " << totalCancel << "\n";
        rpt << "    Unique Customers        : " << totalCust << " (Active bookers)\n";
        rpt << "    Cancellation Rate       : " << fmtPct(totalCancel, totalBook) << "\n\n";
        rpt << "[2] FINANCIAL PERFORMANCE\n";
        rpt << "    Total Revenue           : " << fmtMoney(totalRev) << "\n";
        rpt << "    Total Transactions      : " << totalOrders << "\n";
        rpt << "    Average Order Value     : " << fmtMoney(totalOrders > 0 ? totalRev / totalOrders : 0) << "\n";
        rpt << "    Gross Profit (Est 60%)  : " << fmtMoney(totalRev * 0.6) << "\n\n";
        rpt << "[3] SERVICE CHANNELS\n";
        rpt << "    Dine-In (Staff POS)     : " << staffOrders << " (" << fmtPct(staffOrders, totalOrders) << ")\n";
        rpt << "    Takeaway/App            : " << custOrders << " (" << fmtPct(custOrders, totalOrders) << ")\n";
        rpt << "    Peak Business Shift     : " << peakSession << "\n\n";
        rpt << "[4] MENU INTELLIGENCE\n";
        rpt << "    Star Item (This Month)  : " << popMonth << "\n";
        rpt << "    Trending (Last 7 Days)  : " << popWeek << "\n\n";
        rpt << "==============================================================\n";
        rpt << " END OF REPORT\n";
        rpt << "==============================================================\n";
        cout << rpt.str();
        string filename = "Report_" + to_string(y) + "_" + (m < 10 ? "0" : "") + to_string(m) + ".txt";
        ofstream outFile(filename);
        if (outFile.is_open()) { outFile << rpt.str(); outFile.close(); cout << "\n  [SUCCESS] Report exported to file: " << filename << endl; }
        else { cout << "\n  [ERROR] Could not save file." << endl; }
        InputValidator::pause();
    }
};



class UserManager {
public:
    void viewUsers(string role) {
        InputValidator::printHeader((role == "staff" ? "STAFF" : "CUSTOMER") + string(" LIST"));
        stringstream ss; ss << "SELECT user_id, username, full_name, email, points FROM users WHERE role = '" << role << "'";
        MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(ss.str());
        cout << "  " << left << setw(5) << "ID" << setw(15) << "User" << setw(20) << "Name" << setw(20) << "Email" << (role == "customer" ? "Points" : "") << endl;
        cout << "  " << string(80, '-') << endl;
        if (res) {
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                cout << "  " << left << setw(5) << row[0] << setw(15) << row[1] << setw(20) << (row[2] ? row[2] : "-") << setw(20) << (row[3] ? row[3] : "-");
                if (role == "customer") cout << (row[4] ? row[4] : "0");
                cout << endl;
            }
            mysql_free_result(res);
        }
        InputValidator::pause();
    }
    void addStaff() {
        InputValidator::printHeader("ADD NEW STAFF");
        string u = InputValidator::getString("  Username: ");
        string n = InputValidator::getString("  Name: ");
        string e = InputValidator::getString("  Email: ");
        string p = InputValidator::getMaskedInput("  Password: ");
        if (InputValidator::validatePasswordComplexity(p)) {
            stringstream ss; ss << "INSERT INTO users (username, password, full_name, email, role) VALUES ('" << u << "','" << p << "','" << n << "','" << e << "','staff')";
            if (DatabaseManager::getInstance()->executeQuery(ss.str())) cout << "  [Success] Staff added." << endl;
        }
        InputValidator::pause();
    }
    void deleteUser() {
        InputValidator::printHeader("REMOVE USER");
        int id = InputValidator::getInt("  Enter User ID (0 cancel): ");
        if (id > 0 && id != GlobalSession::currentUser->getUserID()) {
            if (DatabaseManager::getInstance()->executeQuery("DELETE FROM users WHERE user_id=" + to_string(id))) cout << "  [Success] Deleted." << endl;
        }
        else if (id == GlobalSession::currentUser->getUserID()) cout << "  [Error] Cannot delete self." << endl;
        InputValidator::pause();
    }
};

class AuthController {
public:
    void login() {
        InputValidator::printHeader("SECURE LOGIN");
        int attempts = 0;
        while (attempts < 3) {
            string u = InputValidator::getString("  Username: ");
            string p = InputValidator::getMaskedInput("  Password: ");
            stringstream ss; ss << "SELECT user_id, username, role, full_name, email, points FROM users WHERE username='" << u << "' AND password='" << p << "'";
            MYSQL_RES* res = DatabaseManager::getInstance()->fetchResult(ss.str());
            if (res && mysql_num_rows(res) > 0) {
                MYSQL_ROW r = mysql_fetch_row(res);
                GlobalSession::login(new User(atoi(r[0]), r[1], r[2], r[3] ? r[3] : "User", r[4] ? r[4] : "", r[5] ? atoi(r[5]) : 0));
                mysql_free_result(res);
                return;
            }
            cout << "  [Error] Invalid. Attempts left: " << (2 - attempts) << endl;
            attempts++;
            if (res) mysql_free_result(res);
        }
        cout << "  [Locked] Too many attempts." << endl; InputValidator::pause();
    }

    void registerUser() {
        InputValidator::printHeader("NEW REGISTRATION");
        string u = InputValidator::getString("  Username: ");
        string n = InputValidator::getString("  Name: ");
        string e = InputValidator::getString("  Email: ");
        string p;
        while (true) {
            p = InputValidator::getMaskedInput("  Password: ");
            if (InputValidator::validatePasswordComplexity(p)) {
                break;
            }
            cout << "  [System] Please try a stronger password.\n" << endl;
        }
        stringstream ss;
        ss << "INSERT INTO users (username, password, full_name, email, role) VALUES ('" << u << "','" << p << "','" << n << "','" << e << "','customer')";

        if (DatabaseManager::getInstance()->executeQuery(ss.str()))
            cout << "\n  [Success] Registered! You can now login. Use code WELCOME10 for discount." << endl;
        else
            cout << "\n  [Error] Username taken." << endl;

        InputValidator::pause();
    }
};

// ==========================================
// 6. MAIN MENUS
// ==========================================

void adminMenu() {
    MenuController mc; ReportController rc; UserManager um;

    // Auto-Reset Stock if new day (Admin Login Trigger)
    mc.processDailyStockReset();

    while (GlobalSession::isLoggedIn()) {
        InputValidator::printHeader("ADMINISTRATION PANEL");
        cout << "  [ MENU & STOCK ]" << endl;
        cout << "  1. Add New Dish       2. Remove Dish" << endl;
        cout << "  3. Restock Inventory" << endl;
        cout << "\n  [ USERS ]" << endl;
        cout << "  4. Add Staff          5. View Staff List" << endl;
        cout << "  6. View Customers     7. Remove User" << endl;
        cout << "\n  [ ANALYTICS & REPORTS ]" << endl;
        cout << "  8. Inventory Report   9. Profit & Loss" << endl;
        cout << "  10. Revenue Chart     11. Growth Trends" << endl;
        cout << "  12. Top Customers     13. Popular Categories" << endl;
        cout << "  14. Executive Summary 15. Export Full Report" << endl;
        cout << "\n  16. Logout" << endl;

        int c = InputValidator::getInt("\n  Select Option: ");
        switch (c) {
        case 1: mc.addItem(); break; case 2: mc.deleteItem(); break;
        case 3: mc.restockItem(); break;
        case 4: um.addStaff(); break;
        case 5: um.viewUsers("staff"); break;
        case 6: um.viewUsers("customer"); break;
        case 7: um.deleteUser(); break;
        case 8: rc.generateSalesTable(); break;
        case 9: rc.generateSalesSummary(); break;
        case 10: rc.generateTextBarChart(); break;
        case 11: rc.generateSalesGraphSummary(); break;
        case 12: rc.generateLoyaltyReport(); break;
        case 13: rc.generatePopularityChart(); break;
        case 14: rc.generateExecutiveReport(); break;
        case 15: rc.generateComprehensiveReport(); break;
        case 16: GlobalSession::logout(); break;
        default: cout << "  [Error] Invalid choice." << endl; InputValidator::pause();
        }
    }
}

void staffMenu() {
    ReservationController rc; OrderController oc; MenuController mc;
    mc.processDailyStockReset();
    mc.checkLowStock();

    while (GlobalSession::isLoggedIn()) {
        InputValidator::printHeader("STAFF WORKSTATION");
        cout << "  1. Reservation Manager (Active)" << endl;
        cout << "  2. Customer History Lookup" << endl;
        cout << "  3. POS System (New Order)" << endl;
        cout << "  4. View Kitchen Menu" << endl;
        cout << "  5. System Cleanup (Auto-Cancel)" << endl;
        cout << "  6. Logout" << endl;

        int c = InputValidator::getInt("\n  Select Option: ");
        switch (c) {
        case 1: rc.viewAllReservations(); break;
        case 2: rc.searchCustomerHistory(); break;
        case 3: oc.placeOrder(); break;
        case 4: mc.viewMenu(false, true); InputValidator::pause(); break;
        case 5: rc.autoCancelExpiredReservations(); break;
        case 6: GlobalSession::logout(); break;
        default: cout << "  [Error] Invalid choice." << endl; InputValidator::pause();
        }
    }
}

void customerMenu() {
    ReservationController rc; OrderController oc; MenuController mc;
    while (GlobalSession::isLoggedIn()) {
        InputValidator::printHeader("WELCOME, " + GlobalSession::currentUser->getFullName());
        cout << "  Loyalty Points: " << GlobalSession::currentUser->getPoints() << " pts" << endl;
        cout << "  " << string(40, '=') << endl;
        cout << "  1. Book a Table" << endl;
        cout << "  2. My Reservations" << endl;
        cout << "  3. Cancel Reservation" << endl;
        cout << "  4. Order Food / Takeaway" << endl;
        cout << "  5. View Menu" << endl;
        cout << "  6. Redeem Rewards" << endl;
        cout << "  7. Logout" << endl;

        int c = InputValidator::getInt("\n  Select Option: ");
        switch (c) {
        case 1: rc.bookTable(); break;
        case 2: rc.viewMyReservations(); break;
        case 3: rc.cancelReservation(); break;
        case 4: oc.placeOrder(); break;
        case 5: mc.viewMenu(); InputValidator::pause(); break;
        case 6: oc.redeemPoints(); break;
        case 7: GlobalSession::logout(); break;
        default: cout << "  [Error] Invalid choice." << endl; InputValidator::pause();
        }
    }
}

int main() {
    system("title RASAYANG Restaurant System");
    system("color 0E"); // Black Background, Light Yellow Text (Premium feel)
    AuthController auth;
    while (true) {
        InputValidator::printHeader("MAIN MENU");
        cout << "  1. Login to System" << endl;
        cout << "  2. Register New Account" << endl;
        cout << "  3. Exit Application" << endl;

        int c = InputValidator::getInt("\n  Select Option: ");
        if (c == 1) {
            auth.login();
            if (GlobalSession::isLoggedIn()) {
                if (GlobalSession::currentUser->isAdmin()) adminMenu();
                else if (GlobalSession::currentUser->isStaff()) staffMenu();
                else customerMenu();
            }
        }
        else if (c == 2) auth.registerUser();
        else if (c == 3) break;
        else { cout << "  [Error] Invalid choice." << endl; InputValidator::pause(); }
    }
    return 0;
}