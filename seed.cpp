// seed.cpp - Tự động sinh 50 User + 100 Khế ước giả ném vào MySQL
// Biên dịch: g++ -std=c++17 seed.cpp -o seed $(mysql_config --cflags --libs)
#include "db.h"
#include <cmath>
#include <ctime>
#include <set>
using namespace std;

int rnd(int a, int b) { return a + rand() % (b - a + 1); }   // số ngẫu nhiên từ a đến b

const int SO_USER = 50, SO_MENTOR = 20, SO_OFFER = 30, SO_CONTRACT = 100;

// Công thức uy tín (giống Calculate_Reputation của thành viên A)
double weighted(int rating, double raterRep) {
    return (rating - 3.0) * min(log2(raterRep + 2), 5.0);
}

int main() {
    srand(time(0));
    MYSQL* c = connectDB();

    // ---------- 0. Xóa dữ liệu cũ (reset id về 1) ----------
    run(c, "SET FOREIGN_KEY_CHECKS = 0");
    for (string t : {"Notifications", "Reputation_Log", "Token_Transactions", "Reviews", "Contracts",
                     "Bookmarks", "Requests", "Offers", "Categories", "Mentor_Profile", "Users"})
        run(c, "TRUNCATE TABLE " + t);
    run(c, "SET FOREIGN_KEY_CHECKS = 1");

    // ---------- 1. Categories ----------
    string cats[] = {"IT", "Ngoai ngu", "Dai cuong", "Kinh te", "Ky nang mem"};
    for (string name : cats) run(c, "INSERT INTO Categories(Category_Name) VALUES('" + name + "')");

    // ---------- 2. 50 Users (User_ID chạy từ 1 đến 50) ----------
    string ho[]  = {"Nguyen", "Tran", "Le", "Pham", "Hoang"};
    string ten[] = {"An", "Binh", "Chi", "Dung", "Hanh", "Khoa", "Linh", "Minh", "Nam", "Quan"};
    double rep[SO_USER + 1];
    bool elite[SO_USER + 1];
    for (int i = 1; i <= SO_USER; i++) {
        rep[i] = rnd(0, 50);
        elite[i] = rep[i] >= 40;                       // tạm gán Elite, worker sẽ tính lại sau
        string sid = "SV" + string(i < 10 ? "000" : "00") + S(i);
        run(c, "INSERT INTO Users(Student_ID, Full_Name, Password_Hash, Contact_Info, Avatar_URL, "
               "Token, Reputation, Is_Elite, Last_Login) VALUES('" + sid + "', '" +
               ho[rnd(0, 4)] + " Van " + ten[rnd(0, 9)] + "', 'hash_demo_" + S(i) + "', "
               "'zalo.me/09" + S(10000000 + rnd(0, 9999999)) + "', '/img/avatar_" + S(i) + ".png', 3, " +
               S(rep[i]) + ", " + S(elite[i]) + ", NOW() - INTERVAL " + S(rnd(0, 20)) + " DAY)");
        run(c, "INSERT INTO Token_Transactions(User_ID, Amount, Type) VALUES(" + S(i) + ", 3, 'Initial')");
    }
    // 5 user hết Token (41..45) để test "Quỹ sinh tồn"
    run(c, "UPDATE Users SET Token = 0, Last_Login = NOW() - INTERVAL 2 DAY WHERE User_ID BETWEEN 41 AND 45");

    // ---------- 3. Mentor_Profile: 20 user đầu là Mentor ----------
    for (int m = 1; m <= SO_MENTOR; m++)
        run(c, "INSERT INTO Mentor_Profile(Mentor_ID, Status_Updated_At) VALUES(" + S(m) + ", NOW())");

    // ---------- 4. 30 Offers ----------
    string mon[] = {"C++ co ban", "SQL nhap mon", "Tieng Anh giao tiep", "Giai tich 1", "Excel van phong",
                    "Thuyet trinh", "Python", "Kinh te vi mo", "IELTS Writing", "Cau truc du lieu"};
    int offerMentor[SO_OFFER + 1], offerPrice[SO_OFFER + 1];
    for (int o = 1; o <= SO_OFFER; o++) {
        offerMentor[o] = rnd(1, SO_MENTOR);
        // Lớp 0 Token chỉ dành cho Elite
        offerPrice[o] = (elite[offerMentor[o]] && rnd(1, 2) == 1) ? 0 : 1;
        run(c, "INSERT INTO Offers(Mentor_ID, Category_ID, Subject_Name, Description, Price, Duration_Days) VALUES(" +
               S(offerMentor[o]) + ", " + S(rnd(1, 5)) + ", '" + mon[rnd(0, 9)] + "', 'Lop hoc demo so " +
               S(o) + "', " + S(offerPrice[o]) + ", " + S(rnd(7, 60)) + ")");
    }

    // ---------- 5. 100 Contracts (kèm Request + Review) ----------
    set<pair<int, int>> daXin;       // (offer, learner) không được trùng
    set<pair<int, int>> capDangHoc;  // cặp (A,B) chỉ có 1 hợp đồng chưa xong (Mutual Lock)
    int mentorActive[SO_USER + 1] = {0};
    bool offerBusy[SO_OFFER + 1] = {false};

    for (int i = 1; i <= SO_CONTRACT; i++) {
        // chọn offer + learner hợp lệ
        int o, l, m;
        do {
            o = rnd(1, SO_OFFER);
            m = offerMentor[o];
            l = rnd(1, SO_USER);
        } while (l == m || daXin.count({o, l}));
        daXin.insert({o, l});

        // chọn trạng thái: 60% Completed, 20% Active, 20% Awaiting_Review
        int r = rnd(1, 10);
        string st = r <= 6 ? "Completed" : (r <= 8 ? "Active" : "Awaiting_Review");
        pair<int, int> cap = {min(m, l), max(m, l)};
        if (st != "Completed" && (mentorActive[m] >= 3 || offerBusy[o] || capDangHoc.count(cap)))
            st = "Completed";                          // vi phạm luật -> cho thành đã hoàn tất
        if (st != "Completed") {
            mentorActive[m]++; offerBusy[o] = true; capDangHoc.insert(cap);
        }

        // thời gian: s = số ngày trước đây hợp đồng bắt đầu, d = thời lượng
        int d = rnd(7, 30), s;
        if (st == "Completed") s = d + rnd(5, 60);          // đã kết thúc từ lâu
        else if (st == "Active") s = rnd(1, d - 1);         // còn đang chạy
        else s = d + rnd(1, 6);                             // vừa hết hạn 1-6 ngày trước
        string start = "NOW() - INTERVAL " + S(s) + " DAY";
        string end   = "NOW() - INTERVAL " + S(s - d) + " DAY";
        string deadline = (st == "Active") ? "NULL" : "(" + end + ") + INTERVAL 48 HOUR";
        if (st == "Completed") deadline = "(" + end + ") + INTERVAL 48 HOUR";

        // Request (đã Agree) -> Contract
        run(c, "INSERT INTO Requests(Offer_ID, Learner_ID, Status, Created_At, Responded_At) VALUES(" +
               S(o) + ", " + S(l) + ", 'Agree', " + start + " - INTERVAL 1 DAY, " + start + ")");
        long long reqId = mysql_insert_id(c);

        string rs = st == "Completed" ? "Done" : "None";
        bool motReview = (st == "Awaiting_Review" && rnd(1, 2) == 1);   // 1 bên đã chấm, bên kia chưa
        if (motReview) rs = "Awaiting_Partner";
        run(c, "INSERT INTO Contracts(Offer_ID, Request_ID, Mentor_ID, Learner_ID, Token_Cost, Start_Date, "
               "Duration_Days, End_Date, Status, Review_Deadline, Review_Status) VALUES(" +
               S(o) + ", " + S(reqId) + ", " + S(m) + ", " + S(l) + ", " + S(offerPrice[o]) + ", " +
               start + ", " + S(d) + ", " + end + ", '" + st + "', " + deadline + ", '" + rs + "')");
        long long cid = mysql_insert_id(c);

        // Sổ cái Token: learner trả phí, mentor nhận khi hoàn tất
        if (offerPrice[o] > 0) {
            run(c, "INSERT INTO Token_Transactions(User_ID, Contract_ID, Amount, Type) VALUES(" +
                   S(l) + ", " + S(cid) + ", -1, 'Learn')");
            if (st == "Completed")
                run(c, "INSERT INTO Token_Transactions(User_ID, Contract_ID, Amount, Type) VALUES(" +
                       S(m) + ", " + S(cid) + ", 1, 'Teach')");
        }

        // Review: Completed -> 2 review đã hiện; Awaiting (1 bên) -> 1 review đang ẩn
        int nReview = (st == "Completed") ? 2 : (motReview ? 1 : 0);
        for (int k = 0; k < nReview; k++) {
            int rater = (k == 0) ? l : m, ratee = (k == 0) ? m : l;    // k=0: learner chấm mentor
            int star = rnd(3, 5);
            if (rnd(1, 10) == 1) star = rnd(1, 2);                      // thỉnh thoảng có điểm thấp
            double w = weighted(star, rep[rater]);
            string hien = (st == "Completed") ? "1" : "0";              // Double-Blind
            run(c, "INSERT INTO Reviews(Contract_ID, Rater_ID, Ratee_ID, Rating, Rater_Rep_Snapshot, "
                   "Weighted_Score, Is_Revealed) VALUES(" + S(cid) + ", " + S(rater) + ", " + S(ratee) + ", " +
                   S(star) + ", " + D(rep[rater]) + ", " + D(w) + ", " + hien + ")");
            if (st == "Completed")
                run(c, "INSERT INTO Reputation_Log(User_ID, Contract_ID, Points, Reason) VALUES(" +
                       S(ratee) + ", " + S(cid) + ", " + D(w) + ", 'Danh gia hop dong')");
        }
    }

    // ---------- 6. Cập nhật các cột tổng hợp ----------
    run(c, "UPDATE Offers SET Status = 'Busy' WHERE Offer_ID IN "
           "(SELECT Offer_ID FROM Contracts WHERE Status IN ('Active','Awaiting_Review'))");
    run(c, "UPDATE Mentor_Profile mp SET "
           "Active_Contracts = (SELECT COUNT(*) FROM Contracts c WHERE c.Mentor_ID = mp.Mentor_ID "
           "                    AND c.Status IN ('Active','Awaiting_Review')), "
           "Offer_Count = (SELECT COUNT(*) FROM Offers o WHERE o.Mentor_ID = mp.Mentor_ID)");

    // ---------- 7. In thống kê ----------
    for (string t : {"Users", "Mentor_Profile", "Offers", "Requests", "Contracts", "Reviews", "Token_Transactions"})
        cout << t << ": " << query(c, "SELECT COUNT(*) FROM " + t)[0][0] << " dong\n";
    cout << "Contracts theo trang thai:\n";
    for (auto& row : query(c, "SELECT Status, COUNT(*) FROM Contracts GROUP BY Status"))
        cout << "  " << row[0] << ": " << row[1] << "\n";

    mysql_close(c);
    return 0;
}
