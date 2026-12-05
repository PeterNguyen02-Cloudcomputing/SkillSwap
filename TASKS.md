# SkillSwap — Phân Công Công Việc & Tiến Độ (Deadline: 20/12)

## 1. Phân vai phụ trách
- **PM (Lead):** Kiến trúc tổng thể, Docker (`docker-compose.yml`, `Dockerfile`), Review PR, ghép nối hệ thống, chốt báo cáo.
- **Thành viên A (Database):** Thiết kế `database/init.sql`, `database/seed.sql` (11 bảng, khóa ngoại, ràng buộc `UNIQUE`/`CHECK`, tối ưu query).
- **Thành viên B (Backend API - C++):** Viết REST API trong `backend/src/routes/` (Auth, Offer CRUD, Request, Contract, Double-Blind Review, Search/Filter/Pagination).
- **Thành viên C (Worker & Frontend):** Luồng chạy ngầm trong `backend/src/workers/` (Đao phủ 48h `Review_Debt`, Top 25% Elite, Trợ cấp sinh tồn 0 Token) và giao diện trong `frontend/`.

## 2. Checklist theo từng Mốc (Milestones)

### Mốc 1: Nền móng & Hợp đồng dữ liệu (02/12 – 06/12)
- [ ] **PM:** Dựng xong `docker-compose.yml` nối thông container C++ và MySQL.
- [ ] **Dev A:** Hoàn thiện `database/init.sql` đủ 11 bảng (`Users`, `Mentor_Profile`, `Categories`, `Offers`, `Requests`, `Bookmarks`, `Contracts`, `Reviews`, `Token_Transactions`, `Reputation_Log`, `Notifications`). Chốt thống nhất `Token DEFAULT` là `2` hay `3`; giữ `UNIQUE(Offer_ID, Learner_ID)` ở bảng `Requests`.
- [ ] **Dev A:** Tạo `database/seed.sql` có sẵn dữ liệu mẫu (ít nhất 10 user, 20 offer, các trạng thái contract).
- [ ] **Dev B + C:** Chốt API Contract (URL, method, JSON request/response) trước khi code.

### Mốc 2: Nghiệp vụ lõi & Chống spam (07/12 – 13/12)
- [ ] **Dev B:** API Đăng ký / Đăng nhập + quản lý Profile/Contact.
- [ ] **Dev B:** API Tạo/Sửa Offer (khóa sửa khi status khác `Open`), Gửi/Hủy/Duyệt Request (chặn nếu `Review_Debt = TRUE` hoặc `Token = 0` với lớp 1 Token).
- [ ] **Dev B:** API Khớp khế ước (Transaction trừ Token + giới hạn `Max_Concurrent = 3` của Mentor).
- [ ] **Dev B:** API Đánh giá mù kép (`Is_Revealed`), tính `Weighted_Score` + lưu `Rater_Rep_Snapshot`, áp 3 rào cản lớp 0 Token (<= 2 lớp/tháng, Unique Learner, Quality Gate >= 4.0).
- [ ] **Dev C:** Dựng giao diện Skill Feed (Search, Filter Category/0 Token, phân trang 10 bài) + Dashboard + Popup ép đánh giá.

### Mốc 3: Tiến trình ngầm & Tích hợp (14/12 – 17/12)
- [ ] **Dev C:** Hoàn thiện Worker chạy ngầm: Đao phủ 48h (phạt `-1 Reputation`, bật `Review_Debt`), thống kê Top 25% Elite hàng tháng, trợ cấp sinh tồn +1 Token.
- [ ] **All:** Nối Frontend -> Backend -> MySQL chạy full trong Docker.

### Mốc 4: Kiểm thử & Đóng gói nộp bài (18/12 – 20/12)
- [ ] **All:** Test các kịch bản biên (spam click đúp Request, nợ đánh giá bị khóa, lớp 0 Token cho người thường bị chặn).
- [ ] **PM:** Kiểm tra chạy sạch từ đầu trên máy trắng chỉ bằng `docker compose up --build`.
- [ ] **All:** Hoàn thiện báo cáo cuối kỳ + kịch bản demo.

### Cập nhật bổ sung bắt buộc (Anti-Collusion & Logic Fixes)
- [ ] **Dev A:** Thống nhất `Token DEFAULT 3` và thêm `CHECK (Duration_Days >= 7 AND Duration_Days < 365)` trong `init.sql`.
- [ ] **Dev B:** Bổ sung kiểm tra Mutual Lock (cấm 2 khế ước song song giữa cùng cặp `{A, B}`), Pairwise Cooldown 30 ngày và công thức `Calculate_Reputation` mới theo `docs/BUSINESS_LOGIC.md`.
