<p align="center">
  <img src="frontend/logo.png" alt="SkillSwap Logo" width="140" />
</p>

<h1 align="center">SkillSwap — P2P Student Skill-Exchange System</h1>

<p align="center">
  Hệ thống trao đổi kỹ năng ngang hàng (P2P) dành cho sinh viên với nền kinh tế <strong>Token Skill</strong>, đánh giá mù kép (<strong>Double-Blind Review</strong>) và cơ chế chống gian lận / học chéo (<strong>Anti-Collusion</strong>).
</p>

<p align="center">
  <strong>Live Demo:</strong> <a href="https://skillswap-1-sc7y.onrender.com">https://skillswap-1-sc7y.onrender.com</a>
  <br />
  <sub><em>(Backend chạy trên Render Free Tier — nếu server đang ngủ đông sau 15 phút không hoạt động, lần truy cập đầu tiên có thể chờ ~30–50 giây để khởi động lại.)</em></sub>
</p>

---

## Tính năng chính

- **Kinh tế Token Skill:** Mỗi sinh viên khởi tạo với **3 Token**. Học lớp tiêu chuẩn tốn `1 Token` (chuyển sang Mentor khi khớp khế ước); hệ thống có worker trợ cấp sinh tồn `+1 Token` cho sinh viên hết Token nhưng vẫn hoạt động.
- **Skill Feed & Tìm kiếm:** Lọc lớp theo danh mục, tìm theo từ khóa, lọc lớp **0 Token (Miễn phí)**, lưu bài đăng (**Bookmark**) và gửi yêu cầu **Need Matching**.
- **Hạng Mentor Elite (Top 25%):** Tự động xét hạng dựa trên điểm Uy tín (`Reputation`), mở khóa quyền đăng lớp `0 Token` với cơ chế nhân `x3` điểm uy tín khi đạt đủ tiêu chí chất lượng.
- **Quản lý Khế ước & Liên lạc:** Mentor duyệt (`Agree` / `Decline`) yêu cầu ngay trên Dashboard, tự động mở khóa thông tin liên lạc đối tác và giới hạn tối đa `3` khế ước `Active` cùng lúc.
- **Đánh giá mù kép (Double-Blind Review):** Điểm đánh giá 1–5 sao được ẩn cho đến khi cả 2 bên hoàn tất chấm điểm (hạn 48 giờ). Quá hạn sẽ bị worker trừ `-1 Reputation` và gắn cờ `Review_Debt` (tạm khóa tìm lớp mới).
- **Chống thông đồng (Anti-Collusion):** Áp dụng **Mutual Lock** (chặn 2 khế ước song song giữa cùng một cặp sinh viên) và **Pairwise Cooldown 30 ngày** (xem chi tiết tại [`docs/BUSINESS_LOGIC.md`](docs/BUSINESS_LOGIC.md)).

---

## Tech Stack

| Thành phần | Công nghệ |
| --- | --- |
| **Backend API & Workers** | C++17 (`Crow` HTTP framework, `libmysqlclient`, OpenSSL, đa luồng background workers) |
| **Frontend** | HTML5, CSS3 (Responsive + Dark Mode), Vanilla JavaScript, Nginx |
| **Database** | MySQL 8.0 (Local Docker) / TiDB Cloud Starter — MySQL-compatible (Production) |
| **Deployment** | Docker, Docker Compose, Render (Web Service + Static Site) |

---

## Cấu trúc dự án

```text
SkillSwap/
├── backend/
│   ├── include/
│   │   ├── db.h              # MySQL C API wrapper & TransactionGuard
│   │   ├── logic.h           # Nghiệp vụ lõi, Weighted Rating, Mutual Lock, SessionStore
│   │   └── workers.h         # Khai báo tiến trình chạy ngầm
│   ├── src/
│   │   ├── main.cpp          # 12 nhóm REST API (Crow)
│   │   └── workers.cpp       # Worker 48h Review_Debt, Top 25% Elite, Trợ cấp 0 Token
│   ├── Dockerfile
│   └── Makefile
├── database/
│   ├── init.sql              # Schema 11 bảng, khóa ngoại, UNIQUE & CHECK constraints
│   └── seed.sql              # Dữ liệu mẫu (25 sinh viên, danh mục, lớp học, khế ước...)
├── frontend/
│   ├── index.html            # Giao diện web tương tác (Feed, Dashboard, Create Offer, Notifications)
│   ├── styles.css            # Styling + Dark Mode
│   ├── app.js                # Client API & quản lý trạng thái
│   ├── logo.png              # Logo SkillSwap (Team Database)
│   ├── nginx.conf            # Reverse proxy /api/ -> backend:8080
│   └── Dockerfile
├── queries/                  # Tập truy vấn SQL phân tích dữ liệu của từng thành viên
├── docs/
│   └── BUSINESS_LOGIC.md     # Quy tắc nghiệp vụ & công thức Weighted Rating
├── docker-compose.yml
└── .env.example
```

---

## Chạy hệ thống trên máy local (Quick Start)

**Yêu cầu:** Đã cài Docker và Docker Compose.

1. Tạo file biến môi trường từ file mẫu:
   ```bash
   cp .env.example .env
   ```
2. Khởi chạy toàn bộ 3 container (`db`, `backend`, `frontend`):
   ```bash
   docker compose up --build -d
   ```
3. Mở trình duyệt tại:
   - **Web App:** `http://localhost:3000`
   - **Backend API:** `http://localhost:8080`
   - **MySQL 8.0:** `127.0.0.1:3307` (`root` / `123456`, DB `skillswap_db`)
4. Khi không dùng nữa, dừng container để giải phóng RAM:
   ```bash
   docker compose stop
   ```

### Tài khoản demo có sẵn trong `database/seed.sql`

| MSSV (`student_id`) | Mật khẩu | Trạng thái |
| --- | --- | --- |
| `202514600` | `12345678` | Mentor Elite • 5 Token • 48.0 Reputation |
| `202418153` | `87654321` | Mentor Elite • 4 Token • 24.0 Reputation |

*(Bạn cũng có thể đăng ký mới bất kỳ MSSV nào ngay trên giao diện để nhận 3 Token khởi đầu.)*

---

## Danh sách REST API chính

| Nhóm | Endpoint | Mô tả |
| --- | --- | --- |
| **Auth** | `POST /api/register`, `POST /api/login`, `GET /api/me` | Đăng ký (+3 Token), đăng nhập, xem hồ sơ & hợp đồng chờ đánh giá |
| **Feed** | `GET /api/categories`, `GET /api/feed` | Lấy danh mục, tìm kiếm/lọc/phân trang danh sách lớp |
| **Offer** | `POST /api/offers` | Đăng lớp dạy mới (kiểm tra Timebox `7–364 ngày`, quyền Elite cho lớp `0 Token`) |
| **Bookmark** | `POST /api/bookmarks`, `DELETE /api/bookmarks/<offer_id>` | Lưu / bỏ lưu bài đăng |
| **Matching** | `POST /api/requests`, `PUT /api/contracts/agree` | Gửi Need Matching và Mentor duyệt (`Agree` / `Decline`) tạo khế ước |
| **Review** | `POST /api/reviews` | Đánh giá mù kép & mở khóa điểm + tính `Weighted_Score` |
| **Dashboard** | `GET /api/dashboard` | Yêu cầu chờ duyệt, danh sách khế ước và thông tin liên lạc đối tác |
| **Thông báo** | `GET /api/notifications`, `PUT /api/notifications/read` | Xem thông báo và đánh dấu đã đọc |

---

## Thành viên thực hiện (Team Database)

- **Nguyễn Hữu Phước** (`@PeterNguyen02-Cloudcomputing`) — Kiến trúc hệ thống, Docker & Cloud Deployment, Backend Logic & REST API (`main.cpp`, `logic.h`), Frontend UI, `seed.sql` & Queries.
- **Lê Quang Thế** (`@QuangTheLe1412`) — Thiết kế Database Schema 11 bảng (`database/init.sql`) & SQL Queries.
- **Nguyễn Minh Trí** (`@codeweb1505`) — Kết nối Database C++ (`db.h`), Background Workers (`workers.h`, `workers.cpp`) & SQL Queries.

## Tài liệu nghiệp vụ
Xem chi tiết quy tắc chuẩn hóa (Timebox 7–364 ngày, Anti-Collusion học chéo, công thức Weighted Rating) tại [`docs/BUSINESS_LOGIC.md`](docs/BUSINESS_LOGIC.md).
