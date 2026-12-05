# SkillSwap — P2P Student Skill-Exchange System

Hệ thống trao đổi kỹ năng ngang hàng (P2P) dành cho sinh viên với nền kinh tế Token Skill, đánh giá mù kép (Double-Blind Review) và cơ chế chống spam.

## Tech Stack
- **Backend:** C++ (Crow / Drogon)
- **Database:** MySQL 8.0
- **Deployment:** Docker & Docker Compose

## Chạy hệ thống (Quick Start)
1. Copy file môi trường:
   ```bash
   cp .env.example .env
   ```
2. Khởi chạy toàn bộ container:
   ```bash
   docker compose up --build
   ```

## Quy tắc làm việc Git (Bắt buộc)
1. **CẤM đẩy code trực tiếp (direct push) lên `main` và `dev`.**
2. Mọi tính năng mới phải tách nhánh từ `dev` theo định dạng:
   - `feat/<tên>-<tính-năng>` (VD: `feat/an-init-sql`, `feat/binh-auth-api`)
   - `fix/<tên>-<lỗi>` (VD: `fix/binh-token-deduct`)
3. Khi làm xong, tạo **Pull Request** từ nhánh của mình vào nhánh `dev` và tag PM duyệt.
4. Nhánh `main` chỉ dùng để merge từ `dev` khi bản build chạy Docker ổn định.

## Tài liệu nghiệp vụ & Chống gian lận
Xem chi tiết quy tắc chuẩn hóa (Timebox 7–364 ngày, Anti-Collusion học chéo, công thức Weighted Rating) tại [`docs/BUSINESS_LOGIC.md`](docs/BUSINESS_LOGIC.md).
