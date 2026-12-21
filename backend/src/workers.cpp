#include "workers.h"
#include "logic.h"
#include <atomic>
#include <chrono>
#include <ctime>
#include <iostream>
#include <thread>
#include <vector>

namespace skillswap {

namespace {
std::atomic<bool> g_running{false};
std::vector<std::thread> g_threads;

void sleepInterruptible(int totalSeconds) {
    for (int i = 0; i < totalSeconds && g_running.load(); ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
}

bool hasReviewed(Db& db, long long contractId, const std::string& studentId) {
    return db.scalar("SELECT COUNT(*) FROM Reviews WHERE Contract_ID = " +
                     std::to_string(contractId) + " AND Rater_ID = " +
                     db.q(studentId), "0") != "0";
}

bool punishLateUser(Db& db, long long contractId, const std::string& studentId) {
    // Chống phạt trùng nếu đã có log quá hạn cho hợp đồng này
    std::string already = db.scalar(
        "SELECT COUNT(*) FROM Reputation_Logs WHERE Student_ID = " + db.q(studentId) +
        " AND Contract_ID = " + std::to_string(contractId) +
        " AND Reason LIKE 'Overdue 48h%'", "0");
    if (already != "0") return true;

    if (!db.exec("UPDATE Users SET Reputation = GREATEST(Reputation - 1.00, 0.00), "
                 "Review_Debt = TRUE WHERE Student_ID = " + db.q(studentId))) return false;

    if (!db.exec(
            "INSERT INTO Reputation_Logs (Student_ID, Contract_ID, Points, Reason) VALUES (" +
            db.q(studentId) + ", " + std::to_string(contractId) +
            ", -1.00, 'Overdue 48h review penalty (Review_Debt enabled)')")) return false;

    return notifyUser(db, studentId, "OVERDUE_PENALTY",
        "CANH BAO: Ban bi tru 1 Reputation do qua han 48h danh gia. Tam khoa tim lop.",
        contractId);
}

bool insertAutoFiveStar(Db& db, long long contractId,
                        const std::string& lateUser, const std::string& onTimeUser) {
    double rep = std::stod(
        db.scalar("SELECT Reputation FROM Users WHERE Student_ID = " + db.q(lateUser), "0.00"));
    double baseScore = calcBaseWeightedScore(5, rep);

    return db.exec(
        "INSERT INTO Reviews (Contract_ID, Rater_ID, Ratee_ID, Rating, "
        "Rater_Rep_Snapshot, Weighted_Score, Is_Revealed, Is_Auto) VALUES (" +
        std::to_string(contractId) + ", " + db.q(lateUser) + ", " + db.q(onTimeUser) +
        ", 5, " + fmtDec2(rep) + ", " + fmtDec2(baseScore) + ", FALSE, TRUE)");
}
} // namespace

// WORKER 1: Hợp đồng Active đến End_Date -> Awaiting_Review + Review_Deadline (+48h) + nhắc 2 bên
void checkExpiredContracts() {
    Db db;
    Rows rows = db.select(
        "SELECT c.Contract_ID, c.Offer_ID, c.Mentor_ID, c.Learner_ID, o.Subject_Name "
        "FROM Contracts c JOIN Offers o ON c.Offer_ID = o.Offer_ID "
        "WHERE c.Status = 'Active' AND c.End_Date <= NOW()");

    for (const auto& r : rows) {
        long long cid              = std::stoll(r[0]);
        const std::string& offerId = r[1];
        const std::string& mentor  = r[2];
        const std::string& learner = r[3];
        const std::string& subject = r[4];

        TransactionGuard tx(db);
        if (!tx.ok()) continue;

        if (!db.exec(
                "UPDATE Contracts "
                "SET Status = 'Awaiting_Review', "
                "    Review_Deadline = DATE_ADD(End_Date, INTERVAL " +
                std::to_string(REVIEW_HOURS) + " HOUR), "
                "    Review_Status = 'None' "
                "WHERE Contract_ID = " + std::to_string(cid) + " AND Status = 'Active'")) {
            continue;
        }
        if (db.affectedRows() == 0) continue;

        // Khớp state machine trong seed.sql: Offer -> Pending, giảm Active_Contracts của Mentor
        db.exec("UPDATE Offers SET Status = 'Pending' WHERE Offer_ID = " + offerId +
                " AND Status = 'Busy'");
        db.exec("UPDATE Mentor_Profile "
                "SET Active_Contracts = GREATEST(Active_Contracts - 1, 0), "
                "    Student_Intake_Status = CASE WHEN Active_Contracts <= 1 THEN 'Pending' ELSE 'Available' END, "
                "    Status_Updated_At = NOW() "
                "WHERE Mentor_ID = " + db.q(mentor));

        std::string msg = "Khe uoc " + subject + " da ket thuc. Ban co " +
                          std::to_string(REVIEW_HOURS) + " gio de danh gia doi tac.";
        if (!notifyUser(db, mentor, "REVIEW_REMINDER", msg, cid) ||
            !notifyUser(db, learner, "REVIEW_REMINDER", msg, cid)) continue;

        if (tx.commit()) {
            std::cout << "[Worker 1] Contract #" << cid << " -> Awaiting_Review\n";
        }
    }
}

// WORKER 2: Hợp đồng Awaiting_Review quá Review_Deadline -> phạt bên trễ, auto 5★, chốt Completed
void punishLateReviewers() {
    Db db;
    Rows rows = db.select(
        "SELECT Contract_ID, Mentor_ID, Learner_ID "
        "FROM Contracts "
        "WHERE Status = 'Awaiting_Review' AND Review_Deadline < NOW()");

    for (const auto& r : rows) {
        long long cid              = std::stoll(r[0]);
        const std::string& mentor  = r[1];
        const std::string& learner = r[2];

        TransactionGuard tx(db);
        if (!tx.ok()) continue;

        std::string st = db.scalar(
            "SELECT Status FROM Contracts WHERE Contract_ID = " + std::to_string(cid) +
            " FOR UPDATE");
        if (st != "Awaiting_Review") continue;

        bool mentorDone  = hasReviewed(db, cid, mentor);
        bool learnerDone = hasReviewed(db, cid, learner);

        bool ok = true;
        if (!mentorDone)  ok = ok && punishLateUser(db, cid, mentor);
        if (!learnerDone) ok = ok && punishLateUser(db, cid, learner);

        if (mentorDone && !learnerDone) ok = ok && insertAutoFiveStar(db, cid, learner, mentor);
        if (learnerDone && !mentorDone) ok = ok && insertAutoFiveStar(db, cid, mentor, learner);

        ok = ok && finalizeContract(db, cid);
        if (ok && tx.commit()) {
            std::cout << "[Worker 2] Contract #" << cid << " qua 48h -> da phat & chot Completed\n";
        }
    }
}

// WORKER 3a: Trợ cấp sinh tồn (+1 Token cho user Token = 0, active trong 30 ngày, chưa nhận Subsidy 30 ngày qua)
void giveSurvivalToken() {
    Db db;
    Rows rows = db.select(
        "SELECT u.Student_ID FROM Users u "
        "WHERE u.Token = 0 "
        "  AND u.Last_Login >= DATE_SUB(NOW(), INTERVAL " + std::to_string(SURVIVAL_DAYS) + " DAY) "
        "  AND NOT EXISTS ("
        "      SELECT 1 FROM Token_Transactions t "
        "      WHERE t.Student_ID = u.Student_ID "
        "        AND t.Type = 'Subsidy' "
        "        AND t.Created_At >= DATE_SUB(NOW(), INTERVAL " + std::to_string(SURVIVAL_DAYS) + " DAY)"
        "  )");

    for (const auto& r : rows) {
        const std::string& sid = r[0];
        TransactionGuard tx(db);
        if (!tx.ok()) continue;

        bool ok = db.exec("UPDATE Users SET Token = Token + 1 WHERE Student_ID = " + db.q(sid) +
                          " AND Token = 0");
        if (ok && db.affectedRows() == 1) {
            ok = db.exec(
                "INSERT INTO Token_Transactions (Student_ID, Contract_ID, Amount, Type) VALUES (" +
                db.q(sid) + ", NULL, 1, 'Subsidy')");
            ok = ok && notifyUser(db, sid, "SUBSIDY",
                "Ban da nhan 1 Token tro cap sinh ton thang nay do so du Token bang 0.");
            if (ok && tx.commit()) {
                std::cout << "[Worker 3a] Tang 1 Survival Token cho " << sid << "\n";
            }
        }
    }
}

// WORKER 3b: Chốt Top 25% Reputation -> Is_Elite = TRUE
void updateEliteRank() {
    Db db;
    int total = std::stoi(db.scalar("SELECT COUNT(*) FROM Users", "0"));
    if (total == 0) return;

    int topCount = (total + 3) / 4; // làm tròn lên 25%
    std::string threshold = db.scalar(
        "SELECT Reputation FROM Users ORDER BY Reputation DESC "
        "LIMIT 1 OFFSET " + std::to_string(topCount - 1));
    if (threshold.empty()) return;

    TransactionGuard tx(db);
    if (!tx.ok()) return;

    // Lấy danh sách user mới lên hạng để báo thông báo 1 lần
    Rows newlyPromoted = db.select(
        "SELECT Student_ID FROM Users WHERE Is_Elite = FALSE "
        "AND Reputation >= " + threshold + " AND Reputation > 0.00");

    bool ok = db.exec("UPDATE Users SET Is_Elite = FALSE");
    ok = ok && db.exec(
        "UPDATE Users SET Is_Elite = TRUE "
        "WHERE Reputation >= " + threshold + " AND Reputation > 0.00");

    for (const auto& u : newlyPromoted) {
        ok = ok && notifyUser(db, u[0], "ELITE_BADGE",
            "Chuc mung ban lot Top 25% Mentor Uy tin va mo khoa quyen dang lop 0 Token.");
    }

    if (ok && tx.commit()) {
        std::cout << "[Worker 3b] Da chot Elite (Top 25%), nguong Reputation = " << threshold << "\n";
    }
}

void startWorkers() {
    if (g_running.exchange(true)) return;

    g_threads.emplace_back([]() {
        mysql_thread_init();
        while (g_running.load()) {
            try { checkExpiredContracts(); }
            catch (const std::exception& e) { std::cerr << "[Worker 1] " << e.what() << "\n"; }
            sleepInterruptible(WORKER_SLEEP_SECONDS);
        }
        mysql_thread_end();
    });

    g_threads.emplace_back([]() {
        mysql_thread_init();
        while (g_running.load()) {
            try { punishLateReviewers(); }
            catch (const std::exception& e) { std::cerr << "[Worker 2] " << e.what() << "\n"; }
            sleepInterruptible(WORKER_SLEEP_SECONDS);
        }
        mysql_thread_end();
    });

    g_threads.emplace_back([]() {
        mysql_thread_init();
        int lastYearMonth = -1;
        while (g_running.load()) {
            try {
                giveSurvivalToken();
                std::time_t now = std::time(nullptr);
                std::tm tmBuf{};
                localtime_r(&now, &tmBuf);
                int ym = (tmBuf.tm_year + 1900) * 100 + (tmBuf.tm_mon + 1);
                if (ym != lastYearMonth) {
                    updateEliteRank();
                    lastYearMonth = ym;
                }
            } catch (const std::exception& e) {
                std::cerr << "[Worker 3] " << e.what() << "\n";
            }
            sleepInterruptible(WORKER_SLEEP_SECONDS);
        }
        mysql_thread_end();
    });

    std::cout << "[Workers] Da khoi dong 3 tien trinh nen.\n";
}

void stopWorkers() {
    if (!g_running.exchange(false)) return;
    for (auto& t : g_threads) {
        if (t.joinable()) t.join();
    }
    g_threads.clear();
    std::cout << "[Workers] Da dung 3 tien trinh nen.\n";
}

} // namespace skillswap