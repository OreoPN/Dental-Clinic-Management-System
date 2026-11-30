/*
 * Dental Clinic Management System
 * ระบบจัดการคลินิกทันตกรรม แบบ Command Line (CLI) ภาษา C++
 *
 * คอมไพล์:  g++ main.cpp -o dental_clinic -std=c++11
 * รัน:      Windows -> dental_clinic.exe   |   macOS/Linux -> ./dental_clinic
 *
 * ข้อมูลจะถูกบันทึกในโฟลเดอร์ data (สร้างให้อัตโนมัติ)
 * ราคาและกติกาคะแนนเป็นข้อมูลตัวอย่าง แก้ได้ที่ส่วน "ตั้งค่า" ด้านล่าง
 */

#include <iostream>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <ctime>
#include <cctype>
#include <algorithm>
#include <cstdlib>
#include <sys/stat.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <direct.h>
#endif

using namespace std;

// ---------------------------------------------------------------------------
// ตั้งค่า
// ---------------------------------------------------------------------------
const string DATA_DIR = "data";
const string PATIENT_FILE = DATA_DIR + "/patients.txt";
const string HISTORY_FILE = DATA_DIR + "/treatment_history.txt";

const int BAHT_PER_POINT = 25;      // ยอดชำระทุก 25 บาท ได้ 1 คะแนน
const int POINTS_PER_REDEEM = 100;  // ใช้ 100 คะแนน ...
const double REDEEM_VALUE = 50.0;   // ... แลกเป็นส่วนลด 50 บาท

struct Patient {
    string id;
    string name;
    string phone;
    int points;
};

struct Service {
    string id;
    string name;
    double price;
};

struct CartItem {
    Service service;
    int quantity;
};

const vector<Service> SERVICES = {
    {"S01", "ตรวจสุขภาพช่องปาก", 100},
    {"S02", "ขูดหินปูน", 800},
    {"S03", "อุดฟัน", 600},
    {"S04", "ถอนฟัน", 700},
    {"S05", "ฟอกสีฟัน", 3500},
    {"S06", "เอกซเรย์ฟัน", 300}
};

// ---------------------------------------------------------------------------
// จัดตัวอักษรไทยให้ตรงคอลัมน์ (สระบน/ล่างและวรรณยุกต์ไม่กินที่บนจอ)
// ---------------------------------------------------------------------------
int displayWidth(const string& s) {
    int width = 0;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        unsigned int cp;
        int len;
        if (c < 0x80)              { cp = c; len = 1; }
        else if ((c >> 5) == 0x6)  { cp = c & 0x1F; len = 2; }
        else if ((c >> 4) == 0xE)  { cp = c & 0x0F; len = 3; }
        else                       { cp = c & 0x07; len = 4; }
        for (int k = 1; k < len && i + k < s.size(); k++) cp = (cp << 6) | (s[i + k] & 0x3F);
        i += len;
        bool thaiMark = cp == 0x0E31 || (cp >= 0x0E34 && cp <= 0x0E3A) || (cp >= 0x0E47 && cp <= 0x0E4E);
        if (!thaiMark) width++;
    }
    return width;
}

string padLeft(const string& s, int width) {   // ชิดซ้าย
    int w = displayWidth(s);
    return s + string(w < width ? width - w : 0, ' ');
}

string padRight(const string& s, int width) {  // ชิดขวา
    int w = displayWidth(s);
    return string(w < width ? width - w : 0, ' ') + s;
}

string money(double value) {
    stringstream ss;
    ss << fixed << setprecision(2) << value;
    string raw = ss.str();
    string intPart = raw.substr(0, raw.find('.'));
    string decPart = raw.substr(raw.find('.'));
    string result;
    int count = 0;
    for (int i = (int)intPart.size() - 1; i >= 0; i--) {
        result.insert(result.begin(), intPart[i]);
        if (++count % 3 == 0 && i > 0 && intPart[i - 1] != '-') result.insert(result.begin(), ',');
    }
    return result + decPart;
}

void line(char ch = '-', int width = 56) { cout << string(width, ch) << "\n"; }

// ---------------------------------------------------------------------------
// รับค่าจากผู้ใช้ (อ่านทีละบรรทัด กรอกผิดไม่ทำให้โปรแกรมค้าง)
// ---------------------------------------------------------------------------
string trim(const string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

#ifdef _WIN32
// อ่านข้อความจากคีย์บอร์ดบน Windows แบบ Unicode เพื่อให้พิมพ์ภาษาไทยได้
// คืนค่า false ถ้าไม่ได้รันใน Console (เช่น ส่งอินพุตมาจากไฟล์) เพื่อใช้ getline แทน
bool readConsoleLineUtf8(string& out, bool& endOfInput) {
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    if (!GetConsoleMode(input, &mode)) return false;

    wstring wide;
    wchar_t buffer[512];
    DWORD count = 0;
    while (true) {
        if (!ReadConsoleW(input, buffer, 512, &count, nullptr) || count == 0) {
            endOfInput = wide.empty();
            break;
        }
        wide.append(buffer, count);
        if (wide.back() == L'\n') break;
    }
    while (!wide.empty() && (wide.back() == L'\n' || wide.back() == L'\r')) wide.pop_back();

    int size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), nullptr, 0, nullptr, nullptr);
    out.assign(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), &out[0], size, nullptr, nullptr);
    return true;
}
#endif

string readLine(const string& prompt) {
    cout << prompt << flush;
    string text;
#ifdef _WIN32
    bool endOfInput = false;
    if (readConsoleLineUtf8(text, endOfInput)) {
        if (endOfInput) { cout << "\nออกจากโปรแกรม\n"; exit(0); }
        return trim(text);
    }
#endif
    if (!getline(cin, text)) {
        cout << "\nออกจากโปรแกรม\n";
        exit(0);
    }
    return trim(text);
}

string toUpper(string s) {
    for (auto& c : s) c = toupper(static_cast<unsigned char>(c));
    return s;
}

int readInt(const string& prompt, int minValue, int maxValue) {
    while (true) {
        string text = readLine(prompt);
        try {
            size_t used = 0;
            int value = stoi(text, &used);
            if (used == text.size() && value >= minValue && value <= maxValue) return value;
        } catch (...) {}
        cout << "กรุณากรอกตัวเลข " << minValue << "-" << maxValue << "\n";
    }
}

bool askYesNo(const string& prompt) {
    while (true) {
        string answer = toUpper(readLine(prompt));
        if (answer == "Y") return true;
        if (answer == "N") return false;
        cout << "กรุณาตอบ y หรือ n\n";
    }
}

// ---------------------------------------------------------------------------
// ไฟล์ข้อมูล
// ---------------------------------------------------------------------------
void createDataFiles() {
#ifdef _WIN32
    _mkdir(DATA_DIR.c_str());
#else
    mkdir(DATA_DIR.c_str(), 0755);
#endif
    ofstream(PATIENT_FILE, ios::app);
    ofstream(HISTORY_FILE, ios::app);
}

vector<Patient> loadPatients() {
    vector<Patient> patients;
    ifstream file(PATIENT_FILE);
    string row;
    while (getline(file, row)) {
        stringstream ss(row);
        Patient p;
        string pointsText;
        getline(ss, p.id, '|');
        getline(ss, p.name, '|');
        getline(ss, p.phone, '|');
        getline(ss, pointsText, '|');
        if (p.id.empty()) continue;
        try { p.points = stoi(pointsText); } catch (...) { p.points = 0; }
        patients.push_back(p);
    }
    return patients;
}

void savePatients(const vector<Patient>& patients) {
    ofstream file(PATIENT_FILE);
    for (const auto& p : patients) {
        file << p.id << "|" << p.name << "|" << p.phone << "|" << p.points << "\n";
    }
}

string currentDateTime() {
    time_t now = time(nullptr);
    char buffer[20];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", localtime(&now));
    return buffer;
}

string removeBar(string s) {  // กันไม่ให้ | ไปทำไฟล์ข้อมูลเพี้ยน
    for (auto& c : s) if (c == '|') c = '/';
    return s;
}

// ---------------------------------------------------------------------------
// สมาชิก
// ---------------------------------------------------------------------------
int findPatientIndex(const vector<Patient>& patients, const string& key) {
    for (int i = 0; i < (int)patients.size(); i++) {
        if (toUpper(patients[i].id) == toUpper(key) || patients[i].phone == key) return i;
    }
    return -1;
}

string nextPatientId(const vector<Patient>& patients) {
    int maxNumber = 0;
    for (const auto& p : patients) {
        if (p.id.size() > 1 && toupper(p.id[0]) == 'P') {
            try { maxNumber = max(maxNumber, stoi(p.id.substr(1))); } catch (...) {}
        }
    }
    stringstream ss;
    ss << "P" << setw(3) << setfill('0') << maxNumber + 1;
    return ss.str();
}

bool isValidPhone(const string& phone) {
    if (phone.size() < 9 || phone.size() > 10) return false;
    for (char c : phone) if (!isdigit(static_cast<unsigned char>(c))) return false;
    return true;
}

void registerPatient() {
    vector<Patient> patients = loadPatients();
    cout << "\n========== ลงทะเบียนสมาชิก ==========\n";

    Patient p;
    p.id = nextPatientId(patients);
    cout << "รหัสสมาชิกใหม่: " << p.id << "\n";

    p.name = removeBar(readLine("ชื่อ-นามสกุล: "));
    if (p.name.empty()) {
        cout << "ไม่ได้กรอกชื่อ ยกเลิกการลงทะเบียน\n";
        return;
    }

    while (true) {
        p.phone = readLine("เบอร์โทรศัพท์ (ตัวเลข 9-10 หลัก): ");
        p.phone.erase(remove(p.phone.begin(), p.phone.end(), '-'), p.phone.end());
        if (!isValidPhone(p.phone)) { cout << "เบอร์โทรไม่ถูกต้อง\n"; continue; }
        if (findPatientIndex(patients, p.phone) != -1) { cout << "เบอร์นี้ลงทะเบียนไว้แล้ว\n"; return; }
        break;
    }

    p.points = 0;
    patients.push_back(p);
    savePatients(patients);
    cout << "✔ ลงทะเบียนเรียบร้อย คุณ" << p.name << " (รหัส " << p.id << ")\n";
}

void showPatients() {
    vector<Patient> patients = loadPatients();
    cout << "\n========== รายชื่อสมาชิก ==========\n";
    if (patients.empty()) {
        cout << "ยังไม่มีข้อมูลสมาชิก\n";
        return;
    }
    cout << padLeft("รหัส", 8) << padLeft("ชื่อ", 26) << padLeft("เบอร์โทร", 14) << padRight("คะแนน", 8) << "\n";
    line('-', 56);
    for (const auto& p : patients) {
        cout << padLeft(p.id, 8) << padLeft(p.name, 26) << padLeft(p.phone, 14)
             << padRight(to_string(p.points), 8) << "\n";
    }
    cout << "รวม " << patients.size() << " คน\n";
}

void checkPoints() {
    vector<Patient> patients = loadPatients();
    string key = readLine("\nกรอกรหัสสมาชิกหรือเบอร์โทร: ");
    int index = findPatientIndex(patients, key);
    if (index == -1) {
        cout << "ไม่พบสมาชิก\n";
        return;
    }
    const Patient& p = patients[index];
    cout << "ชื่อสมาชิก: " << p.name << " (" << p.id << ")\n";
    cout << "คะแนนสะสม: " << p.points << " คะแนน\n";
    cout << "แลกเป็นส่วนลดได้สูงสุด: " << money((p.points / POINTS_PER_REDEEM) * REDEEM_VALUE) << " บาท\n";
}

// ---------------------------------------------------------------------------
// บริการและการคิดเงิน
// ---------------------------------------------------------------------------
void showServices() {
    cout << "\n========== รายการบริการคลินิกทันตกรรม ==========\n";
    cout << padLeft("รหัส", 8) << padLeft("บริการ", 28) << padRight("ราคา (บาท)", 14) << "\n";
    line('-', 50);
    for (const auto& s : SERVICES) {
        cout << padLeft(s.id, 8) << padLeft(s.name, 28) << padRight(money(s.price), 14) << "\n";
    }
}

int findService(const string& id) {
    for (int i = 0; i < (int)SERVICES.size(); i++) {
        if (SERVICES[i].id == toUpper(id)) return i;
    }
    return -1;
}

double showCart(const vector<CartItem>& cart) {
    double subtotal = 0;
    cout << "\n" << padLeft("บริการ", 26) << padRight("จำนวน", 7) << padRight("รวม (บาท)", 15) << "\n";
    line('-', 48);
    for (const auto& item : cart) {
        double lineTotal = item.service.price * item.quantity;
        subtotal += lineTotal;
        cout << padLeft(item.service.name, 26) << padRight(to_string(item.quantity), 7)
             << padRight(money(lineTotal), 15) << "\n";
    }
    line('-', 48);
    cout << padRight("รวมค่าบริการ", 33) << padRight(money(subtotal), 15) << "\n";
    return subtotal;
}

void recordTreatment() {
    vector<Patient> patients = loadPatients();
    if (patients.empty()) {
        cout << "ยังไม่มีสมาชิก กรุณาลงทะเบียนก่อน\n";
        return;
    }

    string key = readLine("\nรหัสสมาชิกหรือเบอร์โทรผู้เข้ารับบริการ: ");
    int pi = findPatientIndex(patients, key);
    if (pi == -1) {
        cout << "ไม่พบสมาชิก\n";
        return;
    }
    Patient& patient = patients[pi];
    cout << "ผู้เข้ารับบริการ: " << patient.name << " | คะแนนสะสม " << patient.points << " คะแนน\n";

    // เลือกบริการได้หลายรายการต่อการมาครั้งเดียว
    vector<CartItem> cart;
    showServices();
    while (true) {
        string id = readLine("\nรหัสบริการ (Enter ว่าง = เสร็จสิ้น): ");
        if (id.empty()) break;
        int si = findService(id);
        if (si == -1) { cout << "ไม่พบรหัสบริการ\n"; continue; }
        int qty = readInt("จำนวน (ซี่/ครั้ง): ", 1, 32);
        bool merged = false;
        for (auto& item : cart) {
            if (item.service.id == SERVICES[si].id) { item.quantity += qty; merged = true; }
        }
        if (!merged) cart.push_back({SERVICES[si], qty});
        cout << "✔ เพิ่ม " << SERVICES[si].name << " x " << qty << "\n";
    }

    if (cart.empty()) {
        cout << "ไม่ได้เลือกบริการ ยกเลิกรายการ\n";
        return;
    }

    double subtotal = showCart(cart);

    // แลกคะแนนเป็นส่วนลด
    double discount = 0;
    int usedPoints = 0;
    int maxBlocks = patient.points / POINTS_PER_REDEEM;
    int affordableBlocks = static_cast<int>(subtotal / REDEEM_VALUE);
    if (affordableBlocks < maxBlocks) maxBlocks = affordableBlocks;
    if (maxBlocks > 0) {
        cout << "\nมีคะแนน " << patient.points << " คะแนน ใช้ทุก " << POINTS_PER_REDEEM
             << " คะแนน ลดได้ " << money(REDEEM_VALUE) << " บาท\n";
        int blocks = readInt("ต้องการแลกกี่ชุด (0-" + to_string(maxBlocks) + "): ", 0, maxBlocks);
        usedPoints = blocks * POINTS_PER_REDEEM;
        discount = blocks * REDEEM_VALUE;
    }

    double total = subtotal - discount;
    int earnedPoints = static_cast<int>(total / BAHT_PER_POINT);
    int pointsAfter = patient.points - usedPoints + earnedPoints;

    cout << "\n========== ใบสรุปค่าบริการ ==========\n";
    cout << padLeft("สมาชิก", 20) << patient.name << " (" << patient.id << ")\n";
    cout << padLeft("ค่าบริการ", 20) << padRight(money(subtotal) + " บาท", 18) << "\n";
    cout << padLeft("ส่วนลดจากคะแนน", 20) << padRight(money(discount) + " บาท", 18) << "\n";
    line('-', 38);
    cout << padLeft("ยอดชำระ", 20) << padRight(money(total) + " บาท", 18) << "\n";
    cout << padLeft("คะแนนที่ใช้", 20) << padRight(to_string(usedPoints) + " คะแนน", 18) << "\n";
    cout << padLeft("คะแนนที่ได้รับ", 20) << padRight(to_string(earnedPoints) + " คะแนน", 18) << "\n";
    cout << padLeft("คะแนนคงเหลือ", 20) << padRight(to_string(pointsAfter) + " คะแนน", 18) << "\n";
    line('=', 38);

    if (!askYesNo("ยืนยันการบันทึกบริการหรือไม่ (y/n): ")) {
        cout << "ยกเลิกรายการ (ไม่มีการเปลี่ยนแปลงคะแนน)\n";
        return;
    }

    patient.points = pointsAfter;
    savePatients(patients);

    string services;
    for (size_t i = 0; i < cart.size(); i++) {
        if (i) services += ", ";
        services += cart[i].service.name + " x" + to_string(cart[i].quantity);
    }
    ofstream history(HISTORY_FILE, ios::app);
    history << currentDateTime() << "|" << patient.id << "|" << patient.name << "|"
            << services << "|" << fixed << setprecision(2) << total << "|"
            << earnedPoints << "|" << usedPoints << "\n";

    cout << "✔ บันทึกข้อมูลเรียบร้อย\n";
}

void showTreatmentHistory() {
    string filter = readLine("\nรหัสสมาชิกที่ต้องการดู (Enter ว่าง = ทั้งหมด): ");
    ifstream file(HISTORY_FILE);
    string row;
    int found = 0;
    double sum = 0;
    cout << "\n========== ประวัติการเข้ารับบริการ ==========\n";

    while (getline(file, row)) {
        stringstream ss(row);
        string date, id, name, services, price, earned, used;
        getline(ss, date, '|');
        getline(ss, id, '|');
        getline(ss, name, '|');
        getline(ss, services, '|');
        getline(ss, price, '|');
        getline(ss, earned, '|');
        getline(ss, used, '|');
        if (date.empty()) continue;
        if (!filter.empty() && toUpper(id) != toUpper(filter)) continue;

        found++;
        try { sum += stod(price); } catch (...) {}
        cout << "\nวันที่: " << date << "\n"
             << "สมาชิก: " << name << " (" << id << ")\n"
             << "บริการ: " << services << "\n"
             << "ยอดชำระ: " << price << " บาท | ได้ " << earned << " คะแนน";
        if (!used.empty() && used != "0") cout << " | ใช้ " << used << " คะแนน";
        cout << "\n";
        line('-', 44);
    }

    if (!found) cout << "ยังไม่มีประวัติการเข้ารับบริการ\n";
    else cout << "รวม " << found << " ครั้ง | ยอดรวม " << money(sum) << " บาท\n";
}

// ---------------------------------------------------------------------------
// โปรแกรมหลัก
// ---------------------------------------------------------------------------
int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);   // ให้แสดงภาษาไทยใน Terminal ของ Windows ได้
    SetConsoleCP(CP_UTF8);
#endif
    createDataFiles();

    while (true) {
        cout << "\n============================================\n";
        cout << "       DENTAL CLINIC MANAGEMENT SYSTEM\n";
        cout << "============================================\n";
        cout << "1. ลงทะเบียนสมาชิก\n";
        cout << "2. แสดงรายชื่อสมาชิก\n";
        cout << "3. แสดงรายการบริการและราคา\n";
        cout << "4. บันทึกการเข้ารับบริการ\n";
        cout << "5. ดูประวัติการเข้ารับบริการ\n";
        cout << "6. ตรวจสอบคะแนนสะสม\n";
        cout << "0. ออกจากโปรแกรม\n";

        int choice = readInt("เลือกเมนู: ", 0, 6);
        switch (choice) {
            case 1: registerPatient(); break;
            case 2: showPatients(); break;
            case 3: showServices(); break;
            case 4: recordTreatment(); break;
            case 5: showTreatmentHistory(); break;
            case 6: checkPoints(); break;
            case 0:
                cout << "ปิดโปรแกรมเรียบร้อย\n";
                return 0;
        }
    }
}
