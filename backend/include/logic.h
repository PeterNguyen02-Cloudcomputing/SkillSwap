#pragma once
#include "db.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>

namespace skillswap {

// ---------- 1. Hash mật khẩu & Session ----------

inline std::string toHex(const unsigned char* data, size_t len) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (size_t i = 0; i < len; ++i) oss << std::setw(2) << static_cast<int>(data[i]);
    return oss.str();
}

inline std::string sha256Hex(const std::string& input) {
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int hashLen = 0;
    EVP_Digest(input.data(), input.size(), hash, &hashLen, EVP_sha256(), nullptr);
    return toHex(hash, hashLen);
}

inline std::string randomHex(size_t bytes = 16) {
    std::vector<unsigned char> buf(bytes);
    RAND_bytes(buf.data(), static_cast<int>(bytes));
    return toHex(buf.data(), bytes);
}

// Định dạng mới: "sha256$<salt>$<hex>" (khác "$2b$..." và plaintext trong seed.sql)
inline std::string hashPassword(const std::string& plain) {
    std::string salt = randomHex(8);
    return "sha256$" + salt + "$" + sha256Hex(salt + ":" + plain);
}

inline bool verifyPassword(const std::string& plain, const std::string& stored) {
    if (stored.rfind("sha256$", 0) == 0) {
        size_t p1 = stored.find('$', 7);
        if (p1 == std::string::npos) return false;
        std::string salt = stored.substr(7, p1 - 7);
        std::string expected = stored.substr(p1 + 1);
        return sha256Hex(salt + ":" + plain) == expected;
    }
    // Hỗ trợ trực tiếp tài khoản demo trong seed.sql (vd: 202514600 / 12345678)
    return plain == stored;
}

class SessionStore {
public:
    std::string create(const std::string& studentId) {
        std::string sid = randomHex(24);
        std::lock_guard<std::mutex> lock(mu_);
        sessions_[sid] = studentId;
        return sid;
    }
    std::string lookup(const std::string& sid) {
        std::lock_guard<std::mutex> lock(mu_);
        auto it = sessions_.find(sid);
        return (it != sessions_.end()) ? it->second : "";
    }
    void remove(const std::string& sid) {
        std::lock_guard<std::mutex> lock(mu_);
        sessions_.erase(sid);
    }
private:
    std::mutex mu_;
    std::unordered_map<std::string, std::string> sessions_;
};

// ---------- 2. Helper số thực & Thông báo ----------

inline std::string fmtDec2(double val) {
    if (std::abs(val) < 0.005) val = 0.0;
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << val;
    return oss.str();
}

inline bool notifyUser(Db& db, const std::string& studentId,
                       const std::string& type, const std::string& message,
                       long long contractId = 0) {
    std::string ct = (contractId > 0) ? std::to_string(contractId) : "NULL";
    return db.exec(
        "INSERT INTO Notifications (Student_ID, Contract_ID, Type, Message, Is_Read) VALUES (" +
        db.q(studentId) + ", " + ct + ", " + db.q(type) + ", " + db.q(message) + ", FALSE)");
}

// ---------- 3. Luật chống thông đồng & Reputation ----------

// Mutual Lock: giữa {a, b} chỉ tối đa 1 hợp đồng Active hoặc Awaiting_Review
inline bool hasMutualLock(Db& db, const std::string& a, const std::string& b) {
    std::string cnt = db.scalar(
        "SELECT COUNT(*) FROM Contracts "
        "WHERE Status IN ('Active', 'Awaiting_Review') "
        "  AND ((Mentor_ID = " + db.q(a) + " AND Learner_ID = " + db.q(b) + ") "
        "    OR (Mentor_ID = " + db.q(b) + " AND Learner_ID = " + db.q(a) + "))", "0");
    return std::stoi(cnt) > 0;
}

// Pairwise Cooldown 30 ngày: mỗi cặp {a, b} chỉ nhận điểm Rep tối đa 1 hợp đồng / 30 ngày
inline bool inPairwiseCooldown(Db& db, const std::string& a, const std::string& b,
                               long long currentContractId) {
    std::string cnt = db.scalar(
        "SELECT COUNT(*) FROM Reputation_Logs rl "
        "JOIN Contracts c ON rl.Contract_ID = c.Contract_ID "
        "WHERE c.Contract_ID <> " + std::to_string(currentContractId) + " "
        "  AND rl.Created_At >= DATE_SUB(NOW(), INTERVAL 30 DAY) "
        "  AND rl.Points <> 0 "
        "  AND (rl.Reason IS NULL OR rl.Reason NOT LIKE 'Overdue 48h%') "
        "  AND ((c.Mentor_ID = " + db.q(a) + " AND c.Learner_ID = " + db.q(b) + ") "
        "    OR (c.Mentor_ID = " + db.q(b) + " AND c.Learner_ID = " + db.q(a) + "))", "0");
    return std::stoi(cnt) > 0;
}

// 3 rào cản chống farm lớp 0 Token: Quality >= 4, Unique Learner, tối đa 2 lần/tháng
inline bool eligibleForZeroTokenBonus(Db& db, const std::string& mentorId,
                                      const std::string& learnerId, int rating,
                                      long long currentContractId) {
    if (rating < 4) return false;

    std::string prev = db.scalar(
        "SELECT COUNT(*) FROM Contracts "
        "WHERE Mentor_ID = " + db.q(mentorId) + " AND Learner_ID = " + db.q(learnerId) +
        "  AND Status = 'Completed' AND Contract_ID <> " + std::to_string(currentContractId), "0");
    if (std::stoi(prev) > 0) return false;

    std::string monthlyBonus = db.scalar(
        "SELECT COUNT(*) FROM Reputation_Logs "
        "WHERE Student_ID = " + db.q(mentorId) +
        "  AND Reason LIKE 'Zero-token class x3 reward%' "
        "  AND YEAR(Created_At) = YEAR(NOW()) AND MONTH(Created_At) = MONTH(NOW())", "0");
    return std::stoi(monthlyBonus) < 2;
}

inline double calcBaseWeightedScore(int rating, double raterRep) {
    double weight = std::min(std::log2(std::max(0.0, raterRep) + 2.0), 5.0);
    double raw = (static_cast<double>(rating) - 3.0) * weight;
    return std::round(raw * 100.0) / 100.0;
}

// Mở khóa Double-Blind Review, cộng/trừ Reputation (kèm x3 lớp 0 Token), chốt Completed & mở lại Offer
// (Gọi BÊN TRONG TransactionGuard đang mở)
inline bool finalizeContract(Db& db, long long contractId) {
    Rows ct = db.select(
        "SELECT Offer_ID, Mentor_ID, Learner_ID, Token_Cost, Status "
        "FROM Contracts WHERE Contract_ID = " + std::to_string(contractId) + " FOR UPDATE");
    if (ct.empty()) return false;

    std::string offerId   = ct[0][0];
    std::string mentorId  = ct[0][1];
    std::string learnerId = ct[0][2];
    int tokenCost         = std::stoi(ct[0][3]);
    std::string oldStatus = ct[0][4];

    Rows revs = db.select(
        "SELECT Rater_ID, Ratee_ID, Rating, Weighted_Score, Is_Auto "
        "FROM Reviews WHERE Contract_ID = " + std::to_string(contractId) +
        " AND Is_Revealed = FALSE");

    for (const auto& rv : revs) {
        const std::string& rater = rv[0];
        const std::string& ratee = rv[1];
        int rating               = std::stoi(rv[2]);
        double baseScore         = std::stod(rv[3]);
        bool isAuto              = (rv[4] == "1");

        double delta = baseScore;
        std::string reason;

        if (inPairwiseCooldown(db, rater, ratee, contractId)) {
            delta = 0.0;
            reason = "Pairwise 30-day cooldown (0 points)";
        } else if (isAuto) {
            reason = "Auto 5-star protection (partner missed 48h deadline)";
        } else if (tokenCost == 0 && ratee == mentorId && delta > 0.0 &&
                   eligibleForZeroTokenBonus(db, mentorId, learnerId, rating, contractId)) {
            delta = std::round(baseScore * 3.0 * 100.0) / 100.0;
            reason = "Zero-token class x3 reward (" + fmtDec2(baseScore) + " x 3)";
        } else if (rating <= 2) {
            reason = "Low rating penalty (" + std::to_string(rating) + " stars weighted)";
        } else if (rating == 3) {
            reason = "Double-blind review completed (3 stars - neutral)";
        } else {
            reason = "Double-blind review completed (" + std::to_string(rating) + " stars)";
        }

        if (delta != 0.0) {
            if (!db.exec("UPDATE Users SET Reputation = GREATEST(Reputation + (" + fmtDec2(delta) +
                         "), 0.00) WHERE Student_ID = " + db.q(ratee))) return false;
        }
        if (!db.exec(
                "INSERT INTO Reputation_Logs (Student_ID, Contract_ID, Points, Reason) VALUES (" +
                db.q(ratee) + ", " + std::to_string(contractId) + ", " + fmtDec2(delta) + ", " +
                db.q(reason) + ")")) return false;
    }

    if (!db.exec("UPDATE Reviews SET Is_Revealed = TRUE WHERE Contract_ID = " +
                 std::to_string(contractId))) return false;

    if (!db.exec("UPDATE Contracts SET Status = 'Completed', Review_Status = 'Done' "
                 "WHERE Contract_ID = " + std::to_string(contractId))) return false;

    // Mở lại Offer về Available (nếu đang Busy hoặc Pending)
    if (!db.exec("UPDATE Offers SET Status = 'Available' WHERE Offer_ID = " + offerId +
                 " AND Status IN ('Busy', 'Pending')")) return false;

    // Đồng bộ lại Mentor_Profile theo số Contract thực tế đang chạy
    if (oldStatus == "Active") {
        db.exec("UPDATE Mentor_Profile SET Active_Contracts = GREATEST(Active_Contracts - 1, 0) "
                "WHERE Mentor_ID = " + db.q(mentorId));
    }

    int activeCnt = std::stoi(db.scalar(
        "SELECT COUNT(*) FROM Contracts WHERE Mentor_ID = " + db.q(mentorId) +
        " AND Status = 'Active'", "0"));
    int awaitingCnt = std::stoi(db.scalar(
        "SELECT COUNT(*) FROM Contracts WHERE Mentor_ID = " + db.q(mentorId) +
        " AND Status = 'Awaiting_Review'", "0"));
    int maxConc = std::stoi(db.scalar(
        "SELECT Max_Concurrent FROM Mentor_Profile WHERE Mentor_ID = " + db.q(mentorId), "3"));

    std::string intakeStatus = "Available";
    if (activeCnt >= maxConc) intakeStatus = "Busy";
    else if (activeCnt == 0 && awaitingCnt > 0) intakeStatus = "Pending";

    db.exec("UPDATE Mentor_Profile SET Active_Contracts = " + std::to_string(activeCnt) +
            ", Student_Intake_Status = " + db.q(intakeStatus) +
            ", Status_Updated_At = NOW() WHERE Mentor_ID = " + db.q(mentorId));

    return true;
}

} // namespace skillswap