// workers.cpp - 3 tiến trình chạy ngầm (thread) của SkillSwap
// Biên dịch: g++ -std=c++17 workers.cpp -o workers $(mysql_config --cflags --libs) -pthread
// Chạy:      ./workers          (chu kỳ thật)
//            ./workers demo     (quét mỗi 5 giây để test với dữ liệu từ seed.cpp)
#include "db.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <ctime>
#include <mutex>
#include <thread>
using namespace std;

int GIAY_1 = 60, GIAY_2 = 60, GIAY_3 = 3600;
atomic<bool> dangChay{true};
mutex mtx;

void ghiLog(const string& s) {
    lock_guard<mutex> lock(mtx);
    cout << s << endl;
}

void nghi(int giay) { this_thread::sleep_for(chrono::seconds(giay)); }

// Tự mở lại kết nối nếu MySQL ngắt kết nối do worker ngủ lâu (nhất là Worker 3)
MYSQL* damBaoKetNoi(MYSQL* c) {
    if (c && mysql_ping(c) == 0) return c;
    if (c) mysql_close(c);
    return connectDB();
}

int thangHienTai() {
    time_t t = time(nullptr);
    tm tmNow{};
#ifdef _WIN32
    localtime_s(&tmNow, &t);
#else
    localtime_r(&t, &tmNow);
#endif
    return tmNow.tm_mon;
}

// ============================================================
// WORKER 1: Hợp đồng hết hạn -> Awaiting_Review + báo đánh giá 48h
// ============================================================
void worker1() {
    MYSQL* c = connectDB();
    while (dangChay) {
        c = damBaoKetNoi(c);
        Rows ds = query(c,
            "SELECT Contract_ID, Mentor_ID, Learner_ID FROM Contracts "
            "WHERE Status = 'Active' AND End_Date <= NOW()");

        if (!ds.empty()) {
            bool ok = run(c, "START TRANSACTION");
            string msg = "'Khe uoc da ket thuc. Ban co 48 gio de danh gia.'";
            for (const auto& r : ds) {
                string hd = r[0], mentor = r[1], learner = r[2];
                ok = ok && run(c, "UPDATE Contracts SET Status = 'Awaiting_Review', "
                                  "Review_Deadline = NOW() + INTERVAL 48 HOUR "
                                  "WHERE Contract_ID = " + hd + " AND Status = 'Active'");
                ok = ok && run(c, "INSERT INTO Notifications(User_ID, Contract_ID, Type, Message) VALUES "
                                  "(" + mentor + ", " + hd + ", 'Review_Reminder', " + msg + "), "
                                  "(" + learner + ", " + hd + ", 'Review_Reminder', " + msg + ")");
            }
            run(c, ok ? "COMMIT" : "ROLLBACK");
            if (ok) ghiLog("[Worker1] " + S(ds.size()) + " hop dong het han -> Awaiting_Review");
        }
        nghi(GIAY_1);
    }
    mysql_close(c);
}

// ============================================================
// WORKER 2: "Cảnh sát 48h" - Phạt quá hạn & đóng hợp đồng
// ============================================================
bool daDanhGia(MYSQL* c, const string& hd, const string& user) {
    return !query(c, "SELECT 1 FROM Reviews WHERE Contract_ID = " + hd +
                     " AND Rater_ID = " + user + " LIMIT 1").empty();
}

// Phạt người không chấm (-1 Reputation, khóa tìm lớp); nếu người kia đã chấm -> tự chấm bù 5 sao
bool phatVaChamBu(MYSQL* c, const string& hd, const string& keBung, const string& nguoiTuTe, bool tuCham5Sao) {
    bool ok = true;
    if (tuCham5Sao) {
        Rows kqRep = query(c, "SELECT Reputation FROM Users WHERE User_ID = " + keBung);
        double rep = kqRep.empty() ? 0.0 : stod(kqRep[0][0]);
        double diem = 2.0 * min(log2(max(rep, 0.0) + 2.0), 5.0); // (5 - 3) * min(log2(Rep + 2), 5)

        ok = ok && run(c, "INSERT INTO Reviews(Contract_ID, Rater_ID, Ratee_ID, Rating, Rater_Rep_Snapshot, "
                          "Weighted_Score, Is_Revealed, Is_Auto) VALUES(" + hd + ", " + keBung + ", " + nguoiTuTe +
                          ", 5, " + D(rep) + ", " + D(diem) + ", TRUE, TRUE)");
        ok = ok && run(c, "UPDATE Users SET Reputation = Reputation + " + D(diem) + " WHERE User_ID = " + nguoiTuTe);
        ok = ok && run(c, "INSERT INTO Reputation_Log(User_ID, Contract_ID, Points, Reason) VALUES(" +
                          nguoiTuTe + ", " + hd + ", " + D(diem) + ", 'Auto 5 sao (doi tac qua han)')");
    }

    ok = ok && run(c, "UPDATE Users SET Reputation = GREATEST(Reputation - 1, 0), Review_Debt = TRUE "
                      "WHERE User_ID = " + keBung);
    ok = ok && run(c, "INSERT INTO Reputation_Log(User_ID, Contract_ID, Points, Reason) VALUES(" +
                      keBung + ", " + hd + ", -1, 'Qua han danh gia 48h')");
    ok = ok && run(c, "INSERT INTO Notifications(User_ID, Contract_ID, Type, Message) VALUES(" + keBung + ", " + hd +
                      ", 'Penalty', 'CANH BAO: Ban bi tru 1 Reputation do qua han danh gia. Tinh nang tim lop tam khoa.')");
    return ok;
}

void worker2() {
    MYSQL* c = connectDB();
    while (dangChay) {
        c = damBaoKetNoi(c);
        Rows ds = query(c, "SELECT Contract_ID, Mentor_ID, Learner_ID, Offer_ID, Token_Cost FROM Contracts "
                           "WHERE Status = 'Awaiting_Review' AND Review_Deadline < NOW()");

        for (const auto& r : ds) {
            string hd = r[0], mentor = r[1], learner = r[2], offer = r[3];
            int tokenCost = stoi(r[4]);
            bool mentorCham = daDanhGia(c, hd, mentor);
            bool learnerCham = daDanhGia(c, hd, learner);

            bool ok = run(c, "START TRANSACTION");
            if (ok && !mentorCham)  ok = phatVaChamBu(c, hd, mentor, learner, learnerCham);
            if (ok && !learnerCham) ok = phatVaChamBu(c, hd, learner, mentor, mentorCham);

            // Trả 1 Token công dạy cho Mentor nếu đây là lớp 1 Token (khớp logic với seed.cpp)
            if (ok && tokenCost > 0) {
                ok = run(c, "UPDATE Users SET Token = Token + 1 WHERE User_ID = " + mentor);
                ok = ok && run(c, "INSERT INTO Token_Transactions(User_ID, Contract_ID, Amount, Type) "
                                  "VALUES(" + mentor + ", " + hd + ", 1, 'Teach')");
            }

            ok = ok && run(c, "UPDATE Reviews SET Is_Revealed = TRUE WHERE Contract_ID = " + hd);
            ok = ok && run(c, "UPDATE Contracts SET Status = 'Completed', Review_Status = 'Done' WHERE Contract_ID = " + hd);
            ok = ok && run(c, "UPDATE Offers SET Status = 'Available' WHERE Offer_ID = " + offer);
            ok = ok && run(c, "UPDATE Mentor_Profile SET Active_Contracts = ("
                              "SELECT COUNT(*) FROM Contracts WHERE Mentor_ID = " + mentor +
                              " AND Status IN ('Active','Awaiting_Review')) WHERE Mentor_ID = " + mentor);

            run(c, ok ? "COMMIT" : "ROLLBACK");
            ghiLog(ok ? "[Worker2] Hop dong #" + hd + " qua han 48h -> da xu ly va dong hop dong"
                      : "[Worker2] Loi SQL o hop dong #" + hd + " -> da ROLLBACK");
        }
        nghi(GIAY_2);
    }
    mysql_close(c);
}

// ============================================================
// WORKER 3: Kinh tế (Quỹ sinh tồn + Chốt Elite Top 25%)
// ============================================================
void quySinhTon(MYSQL* c) {
    Rows ds = query(c,
        "SELECT u.User_ID FROM Users u "
        "WHERE u.Token = 0 AND u.Last_Login >= NOW() - INTERVAL 30 DAY "
        "AND NOT EXISTS ("
        "  SELECT 1 FROM Token_Transactions t "
        "  WHERE t.User_ID = u.User_ID AND t.Type = 'Subsidy' AND t.Created_At >= NOW() - INTERVAL 30 DAY)");
    if (ds.empty()) return;

    bool ok = run(c, "START TRANSACTION");
    for (const auto& r : ds) {
        string id = r[0];
        ok = ok && run(c, "UPDATE Users SET Token = Token + 1 WHERE User_ID = " + id + " AND Token = 0");
        ok = ok && run(c, "INSERT INTO Token_Transactions(User_ID, Amount, Type) VALUES(" + id + ", 1, 'Subsidy')");
        ok = ok && run(c, "INSERT INTO Notifications(User_ID, Type, Message) VALUES(" + id +
                          ", 'Subsidy', 'Ban duoc tang 1 Token Skill (quy sinh ton).')");
    }
    run(c, ok ? "COMMIT" : "ROLLBACK");
    if (ok) ghiLog("[Worker3] Tang Token sinh ton cho " + S(ds.size()) + " user");
}

void chotElite(MYSQL* c) {
    Rows kqTong = query(c, "SELECT COUNT(*) FROM Users");
    if (kqTong.empty()) return;
    int tong = stoi(kqTong[0][0]);
    if (tong == 0) return;

    int k = max(1, (int)ceil(tong * 0.25));
    Rows kqNguong = query(c, "SELECT Reputation FROM Users ORDER BY Reputation DESC LIMIT 1 OFFSET " + S(k - 1));
    if (kqNguong.empty()) return;

    string nguong = kqNguong[0][0];
    if (run(c, "UPDATE Users SET Is_Elite = (Reputation >= " + nguong + " AND Reputation > 0)")) {
        Rows kqElite = query(c, "SELECT COUNT(*) FROM Users WHERE Is_Elite = TRUE");
        ghiLog("[Worker3] Chot Elite: nguong Reputation = " + nguong + ", so Elite = " + (kqElite.empty() ? "0" : kqElite[0][0]));
    }
}

void worker3() {
    MYSQL* c = connectDB();
    int thangDaChot = -1;
    while (dangChay) {
        c = damBaoKetNoi(c);
        quySinhTon(c);

        int thangNay = thangHienTai();
        if (thangNay != thangDaChot) {
            chotElite(c);
            thangDaChot = thangNay;
        }
        nghi(GIAY_3);
    }
    mysql_close(c);
}

// ============================================================
int main(int argc, char* argv[]) {
    if (argc > 1 && string(argv[1]) == "demo") GIAY_1 = GIAY_2 = GIAY_3 = 5;
    ghiLog("Bat dau 3 worker (Ctrl+C de dung)...");

    thread t1(worker1), t2(worker2), t3(worker3);
    t1.join(); t2.join(); t3.join();
    return 0;
}
