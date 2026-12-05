# SkillSwap — Chốt Quy Tắc Nghiệp Vụ & Chống Gian Lận

## 1. Tham số hệ thống thống nhất (Source of Truth)
- **Vốn khởi tạo:** `Token = 3`, `Reputation = 0`, `Is_Elite = FALSE`.
- **Thời lượng khế ước (Timebox):** Bắt buộc `7 <= Duration_Days < 365` (chặn ở cả API `POST /api/offers` và ràng buộc SQL `CHECK`).
- **Giới hạn đồng thời:** Mentor giữ tối đa `3` khế ước `Active` cùng lúc.
- **Hạn đánh giá:** `48 giờ` kể từ khi hết Timebox. Quá hạn bị trừ `-1 Reputation` và bật `Review_Debt = TRUE`.

## 2. Chống thông đồng & Học chéo (Anti-Collusion)
- **Mutual Lock (Khóa song song hai chiều):** Tại một thời điểm, giữa cùng một cặp `{A, B}` chỉ được có tối đa `1` khế ước ở trạng thái `Active` hoặc `Awaiting_Review` (không phân biệt chiều Mentor/Learner). Vi phạm trả lỗi `409 Conflict`.
- **Pairwise Cooldown (Chống cày lặp theo cặp):** Trong vòng `30 ngày`, mỗi cặp vô hướng `(LEAST(Mentor_ID, Learner_ID), GREATEST(Mentor_ID, Learner_ID))` chỉ được tính `Reputation Score` tối đa **1 lần**. Các khế ước sau trong chu kỳ vẫn đổi Token bình thường nhưng `Delta_Rep = 0`.

## 3. Công thức Weighted Rating chuẩn hóa
`Delta_Rep = (Rating - 3.0) * min(log2(Rater_Rep + 2), 5.0)`
- Đánh giá 1–2 sao trừ điểm thật (chặn sàn `Reputation >= 0`).
- Tài khoản mới (`Rater_Rep = 0`) có trọng số cơ sở bằng `1.0`.
- Trần trọng số `W_max = 5.0` ngăn chặn vòng lặp cộng hưởng uy tín.
- Lớp `0 Token` của Elite đạt đủ 3 điều kiện (Rating >= 4.0, Unique Learner, < 2 lớp/tháng) được nhân `x3` trên phần `Delta_Rep` dương.
