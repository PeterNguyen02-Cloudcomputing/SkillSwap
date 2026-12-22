# SkillSwap — Phân Công Công Việc & Tiến Độ Dự Án

## 1. Phân vai phụ trách (Team Database)
- **Nguyễn Hữu Phước (Lead / Full-stack & Infra):** Kiến trúc tổng thể, Docker (`docker-compose.yml`, `Dockerfile`), Cloud Deployment (TiDB Cloud + Render), Backend API & nghiệp vụ lõi (`backend/src/main.cpp`, `backend/include/logic.h`), dữ liệu mẫu (`database/seed.sql`), giao diện người dùng (`frontend/`) và `queries/phuoc_queries.sql`.
- **Lê Quang Thế (Database Design):** Thiết kế schema 11 bảng (`database/init.sql` với khóa ngoại, ràng buộc `UNIQUE`/`CHECK`) và `queries/the_queries.sql`.
- **Nguyễn Minh Trí (Database Connector & Workers):** Lớp kết nối MySQL C++ (`backend/include/db.h`), luồng chạy ngầm (`backend/include/workers.h`, `backend/src/workers.cpp` — Đao phủ 48h `Review_Debt`, xét hạng Top 25% Elite, trợ cấp sinh tồn 0 Token) và `queries/tri_queries.sql`.

## 2. Checklist theo từng Mốc (Milestones)

### Mốc 1: Nền móng & Hợp đồng dữ liệu
- [x] Dựng `docker-compose.yml` nối thông 3 container MySQL 8.0, Backend C++ và Frontend Nginx.
- [x] Hoàn thiện `database/init.sql` đủ 11 bảng (`Users`, `Mentor_Profile`, `Categories`, `Offers`, `Requests`, `Bookmarks`, `Contracts`, `Reviews`, `Token_Transactions`, `Reputation_Logs`, `Notifications`), thống nhất `Token DEFAULT 3` và `UNIQUE(Offer_ID, Learner_ID)` ở bảng `Requests`.
- [x] Tạo `database/seed.sql` với dữ liệu mẫu đầy đủ (25 sinh viên, danh mục, lớp học 0/1 Token, các trạng thái khế ước và thông báo).
- [x] Chốt bộ 12 nhóm REST API giữa Frontend và Backend.

### Mốc 2: Nghiệp vụ lõi & Chống gian lận
- [x] API Đăng ký (`+3 Token` khởi tạo), Đăng nhập (Session + Cookie/Bearer), xem hồ sơ `/api/me`.
- [x] API Tạo Offer (ràng buộc `Duration_Days` từ 7 đến 364 ngày, chỉ Mentor Elite được mở lớp `0 Token`), lưu Bookmark, gửi Request Need Matching (chặn khi `Review_Debt = TRUE`, thiếu Token hoặc vi phạm Mutual Lock).
- [x] API Khớp khế ước (`PUT /api/contracts/agree`) chạy trong `TransactionGuard` trừ/cộng Token, ghi sổ cái `Token_Transactions`, giới hạn `Max_Concurrent = 3`.
- [x] API Đánh giá mù kép (`POST /api/reviews`), tính `Weighted_Score` kèm `Rater_Rep_Snapshot`, áp dụng điều kiện thưởng `x3` cho lớp `0 Token` và Pairwise Cooldown 30 ngày.
- [x] Dựng giao diện web tương tác trong `frontend/` (Skill Feed, Search/Filter/Pagination, Dashboard, tạo Offer, Popup đánh giá mù kép, Thông báo, Dark Mode & Logo thương hiệu).

### Mốc 3: Tiến trình ngầm & Tích hợp
- [x] Hoàn thiện Worker chạy ngầm (`workers.cpp`): tự chuyển hợp đồng hết hạn sang `Awaiting_Review`, phạt `-1 Reputation` & bật `Review_Debt` sau 48h, xét hạng Top 25% Elite và trợ cấp sinh tồn `+1 Token`.
- [x] Nối thông Frontend → Backend → MySQL chạy trọn gói bằng `docker compose up --build`.

### Mốc 4: Kiểm thử & Triển khai Cloud
- [x] Kiểm thử toàn bộ các luồng nghiệp vụ và quy tắc biên theo `docs/BUSINESS_LOGIC.md`.
- [x] Hoàn thiện bộ truy vấn phân tích SQL của cả 3 thành viên trong `queries/`.
- [x] Triển khai bản chạy trực tuyến miễn phí trên **TiDB Cloud Starter** + **Render** (`https://skillswap-1-sc7y.onrender.com`).
