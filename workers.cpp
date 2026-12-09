// workers.cpp - 3 tiến trình chạy ngầm (thread) của SkillSwap
//   Worker 1: hợp đồng hết hạn  -> Awaiting_Review + bắt đầu đếm 48h
//   Worker 2: quá 48h chưa chấm -> phạt -1 Rep, Review_Debt = TRUE, tự chấm 5 sao cho người đúng hạn
//   Worker 3: quỹ sinh tồn (tặng 1 Token) + chốt Elite Top 25% mỗi tháng
// Biên dịch: g++ -std=c++17 workers.cpp -o workers $(mysql_config --cflags --libs) -pthread
// Chạy:      ./workers          (quét theo chu kỳ thật)
//            ./workers demo     (quét mỗi 5 giây để test)
#include "db.h"
#include <chrono>
#include <cmath>
#include <ctime>
#include <mutex>
#include <thread>
using namespace std;

int GIAY_1 = 60, GIAY_2 = 60, GIAY_3 = 3600;    // chu kỳ quét của mỗi worker (giây)
mutex mtx;                                       // để các thread không in chữ lẫn vào nhau

void ghiLog(const string& s) {
    lock_guard<mutex> lock(mtx);
    cout << s << endl;
}

void nghi(int giay) { this_thread::sleep_for(chrono::seconds(giay)); }

// ============================================================
// WORKER 1: hợp đồng đến hạn -> báo đánh giá, đếm ngược 48h
// ============================================================
void worker1() {
    MYSQL* c = connectDB();                      // mỗi thread 1 kết nối riêng
    while (true) {
        // Gửi thông báo cho cả Mentor và Learner TRƯỚC khi đổi trạng thái
        string dieuKien = "FROM Contracts WHERE Status = 'Active' AND End_Date <= NOW()";
        string msg = "'Khe uoc da ket thuc. Ban co 48 gio de danh gia.'";
        run(c, "INSERT INTO Notifications(User_ID, Contract_ID, Type, Message) "
               "SELECT Mentor_ID, Contract_ID, 'Review_Reminder', " + msg + " " + dieuKien);
        run(c, "INSERT INTO Notifications(User_ID, Contract_ID, Type, Message) "
               "SELECT Learner_ID, Contract_ID, 'Review_Reminder', " + msg + " " + dieuKien);

        // Đổi trạng thái + đặt hạn chót 48 giờ
        run(c, "UPDATE Contracts SET Status = 'Awaiting_Review', Review_Deadline = NOW() + INTERVAL 48 HOUR "
               "WHERE Status = 'Active' AND End_Date <= NOW()");
        int n = mysql_affected_rows(c);
        if (n > 0) ghiLog("[Worker1] " + S(n) + " hop dong het han -> Awaiting_Review");
        nghi(GIAY_1);
    }
}

// ============================================================
// WORKER 2: "Cảnh sát 48h"
// ============================================================

// Kiểm tra 1 người (user) trong hợp đồng. Nếu chưa chấm -> bị phạt.
void xuLyNguoiQuaHan(MYSQL* c, string hd, string user, string nguoiKia) {
    // user đã chấm đúng hạn chưa?
    if (query(c, "SELECT COUNT(*) FROM Reviews WHERE Contract_ID = " + hd + " AND Rater_ID = " + user)[0][0] != "0")
        return;                                  // đã chấm -> không bị phạt

    // Nếu người kia đã chấm đúng hạn -> hệ thống tự chấm 5 sao thay user (bảo vệ người tử tế)
    if (query(c, "SELECT COUNT(*) FROM Reviews WHERE Contract_ID = " + hd + " AND Rater_ID = " + nguoiKia)[0][0] != "0") {
        run(c, "INSERT INTO Reviews(Contract_ID, Rater_ID, Ratee_ID, Rating, Rater_Rep_Snapshot, "
               "Weighted_Score, Is_Revealed, Is_Auto) "
               "SELECT " + hd + ", " + user + ", " + nguoiKia + ", 5, Reputation, "
               "(5 - 3) * LEAST(LOG2(Reputation + 2), 5), TRUE, TRUE FROM Users WHERE User_ID = " + user);
        run(c, "UPDATE Users SET Reputation = Reputation + (SELECT Weighted_Score FROM Reviews "
               "WHERE Contract_ID = " + hd + " AND Rater_ID = " + user + ") WHERE User_ID = " + nguoiKia);
        run(c, "INSERT INTO Reputation_Log(User_ID, Contract_ID, Points, Reason) "
               "SELECT " + nguoiKia + ", " + hd + ", Weighted_Score, 'Auto 5 sao (doi tac qua han)' "
               "FROM Reviews WHERE Contract_ID = " + hd + " AND Rater_ID = " + user);
    }

    // Phạt: -1 Reputation (không âm), bật Review_Debt khóa chức năng "Need Matching"
    run(c, "UPDATE Users SET Reputation = GREATEST(Reputation - 1, 0), Review_Debt = TRUE WHERE User_ID = " + user);
    run(c, "INSERT INTO Reputation_Log(User_ID, Contract_ID, Points, Reason) VALUES(" +
           user + ", " + hd + ", -1, 'Qua han danh gia 48h')");
    run(c, "INSERT INTO Notifications(User_ID, Contract_ID, Type, Message) VALUES(" + user + ", " + hd +
           ", 'Penalty', 'CANH BAO: Ban bi tru 1 Reputation do qua han danh gia. Tinh nang tim lop tam khoa.')");
}

void worker2() {
    MYSQL* c = connectDB();
    while (true) {
        // Tìm hợp đồng đang chờ đánh giá mà đã quá hạn 48h
        Rows ds = query(c, "SELECT Contract_ID, Mentor_ID, Learner_ID, Offer_ID FROM Contracts "
                           "WHERE Status = 'Awaiting_Review' AND Review_Deadline < NOW()");
        for (auto& r : ds) {
            string hd = r[0], mentor = r[1], learner = r[2], offer = r[3];
            run(c, "START TRANSACTION");
            xuLyNguoiQuaHan(c, hd, mentor, learner);
            xuLyNguoiQuaHan(c, hd, learner, mentor);
            // Chốt hợp đồng: hiện review, đóng hợp đồng, mở lại Offer, tính lại số hợp đồng của Mentor
            run(c, "UPDATE Reviews SET Is_Revealed = TRUE WHERE Contract_ID = " + hd);
            run(c, "UPDATE Contracts SET Status = 'Completed', Review_Status = 'Done' WHERE Contract_ID = " + hd);
            run(c, "UPDATE Offers SET Status = 'Available' WHERE Offer_ID = " + offer);
            run(c, "UPDATE Mentor_Profile SET Active_Contracts = (SELECT COUNT(*) FROM Contracts "
                   "WHERE Mentor_ID = " + mentor + " AND Status IN ('Active','Awaiting_Review')) "
                   "WHERE Mentor_ID = " + mentor);
            run(c, "COMMIT");
            ghiLog("[Worker2] Hop dong #" + hd + " qua han 48h -> da xu ly phat va dong hop dong");
        }
        nghi(GIAY_2);
    }
}

// ============================================================
// WORKER 3: Kinh tế (quỹ sinh tồn + Elite Top 25%)
// ============================================================

// Tặng 1 Token cho user hết Token, còn hoạt động (đăng nhập trong 30 ngày), chưa nhận trợ cấp trong 30 ngày
void quySinhTon(MYSQL* c) {
    Rows ds = query(c, "SELECT User_ID FROM Users WHERE Token = 0 AND Last_Login >= NOW() - INTERVAL 30 DAY "
                       "AND User_ID NOT IN (SELECT User_ID FROM Token_Transactions "
                       "WHERE Type = 'Subsidy' AND Created_At >= NOW() - INTERVAL 30 DAY)");
    for (auto& r : ds) {
        run(c, "UPDATE Users SET Token = Token + 1 WHERE User_ID = " + r[0]);
        run(c, "INSERT INTO Token_Transactions(User_ID, Amount, Type) VALUES(" + r[0] + ", 1, 'Subsidy')");
        run(c, "INSERT INTO Notifications(User_ID, Type, Message) VALUES(" + r[0] +
               ", 'Subsidy', 'Ban duoc tang 1 Token Skill (quy sinh ton).')");
    }
    if (!ds.empty()) ghiLog("[Worker3] Tang Token sinh ton cho " + S(ds.size()) + " user");
}

// Chốt Elite: user nằm trong top 25% Reputation -> Is_Elite = TRUE, còn lại FALSE
void chotElite(MYSQL* c) {
    int tong = stoi(query(c, "SELECT COUNT(*) FROM Users")[0][0]);
    if (tong == 0) return;
    int k = (int)ceil(tong * 0.25);                          // số người thuộc top 25%
    // Ngưỡng = Reputation của người đứng thứ k (xếp từ cao xuống thấp)
    string nguong = query(c, "SELECT Reputation FROM Users ORDER BY Reputation DESC LIMIT 1 OFFSET " + S(k - 1))[0][0];
    // Reputation > 0 để lúc ai cũng 0 điểm thì không ai thành Elite
    run(c, "UPDATE Users SET Is_Elite = (Reputation >= " + nguong + " AND Reputation > 0)");
    ghiLog("[Worker3] Chot Elite: nguong Reputation = " + nguong + ", so Elite = " +
        query(c, "SELECT COUNT(*) FROM Users WHERE Is_Elite = TRUE")[0][0]);
}

void worker3() {
    MYSQL* c = connectDB();
    int thangDaChot = -1;                                    // tháng gần nhất đã chốt Elite
    while (true) {
        quySinhTon(c);

        time_t t = time(nullptr);
        int thangNay = localtime(&t)->tm_mon;
        if (thangNay != thangDaChot) {                       // sang tháng mới (hoặc mới bật) -> chốt Elite
            chotElite(c);
            thangDaChot = thangNay;
        }
        nghi(GIAY_3);
    }
}

// ============================================================
int main(int argc, char* argv[]) {
    if (argc > 1 && string(argv[1]) == "demo") GIAY_1 = GIAY_2 = GIAY_3 = 5;
    ghiLog("Bat dau 3 worker (Ctrl+C de dung)...");

    thread t1(worker1), t2(worker2), t3(worker3);
    t1.join(); t2.join(); t3.join();                         // chạy mãi mãi
    return 0;
}
