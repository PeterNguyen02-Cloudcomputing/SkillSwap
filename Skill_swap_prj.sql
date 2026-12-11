CREATE DATABASE IF NOT EXISTS skillswap_db;
USE skillswap_db;

CREATE TABLE Users (
    user_id INT AUTO_INCREMENT PRIMARY KEY,
    full_name VARCHAR(100) NOT NULL,
    email VARCHAR(150) NOT NULL UNIQUE,
    password_hash VARCHAR(255) NOT NULL,
    token_balance INT NOT NULL DEFAULT 3 CHECK (token_balance >= 0),
    reputation_score DECIMAL(4, 2) NOT NULL DEFAULT 0.00 CHECK (reputation_score BETWEEN 0.00 AND 5.00),
    review_debt_count INT NOT NULL DEFAULT 0 CHECK (review_debt_count >= 0),
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

CREATE TABLE Mentor_Profile (
    mentor_id INT PRIMARY KEY,
    bio TEXT,
    max_active_classes INT NOT NULL DEFAULT 3 CHECK (max_active_classes > 0),
    is_accepting_students BOOLEAN NOT NULL DEFAULT TRUE,
    is_elite_mentor BOOLEAN NOT NULL DEFAULT FALSE,
    FOREIGN KEY (mentor_id) REFERENCES Users(user_id) ON DELETE CASCADE
);

CREATE TABLE Categories (
    category_id INT AUTO_INCREMENT PRIMARY KEY,
    category_name VARCHAR(100) NOT NULL UNIQUE,
    description TEXT
);

CREATE TABLE Offers (
    offer_id INT AUTO_INCREMENT PRIMARY KEY,
    mentor_id INT NOT NULL,
    category_id INT NOT NULL,
    title VARCHAR(150) NOT NULL,
    description TEXT,
    token_cost TINYINT NOT NULL DEFAULT 1 CHECK (token_cost IN (0, 1)),
    duration_days INT NOT NULL DEFAULT 30 CHECK (duration_days > 0 AND duration_days <= 365),
    status ENUM('Available', 'Full', 'Closed') NOT NULL DEFAULT 'Available',
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (mentor_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    FOREIGN KEY (category_id) REFERENCES Categories(category_id) ON DELETE RESTRICT
);

CREATE TABLE Requests (
    request_id INT AUTO_INCREMENT PRIMARY KEY,
    offer_id INT NOT NULL,
    learner_id INT NOT NULL,
    message TEXT,
    status ENUM('Pending', 'Accepted', 'Rejected', 'Withdrawn') NOT NULL DEFAULT 'Pending',
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (offer_id) REFERENCES Offers(offer_id) ON DELETE CASCADE,
    FOREIGN KEY (learner_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    UNIQUE (offer_id, learner_id)
);

CREATE TABLE Contracts (
    contract_id INT AUTO_INCREMENT PRIMARY KEY,
    request_id INT NOT NULL UNIQUE,
    offer_id INT NOT NULL,
    mentor_id INT NOT NULL,
    learner_id INT NOT NULL,
    status ENUM('Active', 'Completed', 'Cancelled') NOT NULL DEFAULT 'Active',
    started_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    completed_at TIMESTAMP NULL,
    FOREIGN KEY (request_id) REFERENCES Requests(request_id) ON DELETE RESTRICT,
    FOREIGN KEY (offer_id) REFERENCES Offers(offer_id) ON DELETE RESTRICT,
    FOREIGN KEY (mentor_id) REFERENCES Users(user_id) ON DELETE RESTRICT,
    FOREIGN KEY (learner_id) REFERENCES Users(user_id) ON DELETE RESTRICT
);

CREATE TABLE Reviews (
    review_id INT AUTO_INCREMENT PRIMARY KEY,
    contract_id INT NOT NULL,
    reviewer_id INT NOT NULL,
    reviewee_id INT NOT NULL,
    rating TINYINT NOT NULL CHECK (rating BETWEEN 1 AND 5),
    comment TEXT,
    is_revealed BOOLEAN NOT NULL DEFAULT FALSE,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (contract_id) REFERENCES Contracts(contract_id) ON DELETE CASCADE,
    FOREIGN KEY (reviewer_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    FOREIGN KEY (reviewee_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    UNIQUE (contract_id, reviewer_id)
);

CREATE TABLE Token_Transactions (
    transaction_id INT AUTO_INCREMENT PRIMARY KEY,
    user_id INT NOT NULL,
    contract_id INT NULL,
    amount INT NOT NULL,
    transaction_type ENUM('Initial_Grant', 'Contract_Spend', 'Contract_Earn', 'Subsidy', 'Refund') NOT NULL,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (user_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    FOREIGN KEY (contract_id) REFERENCES Contracts(contract_id) ON DELETE SET NULL
);

CREATE TABLE Reputation_Log (
    log_id INT AUTO_INCREMENT PRIMARY KEY,
    user_id INT NOT NULL,
    contract_id INT NULL,
    score_change DECIMAL(4, 2) NOT NULL,
    reason VARCHAR(255) NOT NULL,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (user_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    FOREIGN KEY (contract_id) REFERENCES Contracts(contract_id) ON DELETE SET NULL
);

CREATE TABLE Notifications (
    notification_id INT AUTO_INCREMENT PRIMARY KEY,
    user_id INT NOT NULL,
    content TEXT NOT NULL,
    is_read BOOLEAN NOT NULL DEFAULT FALSE,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (user_id) REFERENCES Users(user_id) ON DELETE CASCADE
);

CREATE INDEX idx_offers_search ON Offers(category_id, token_cost, status);
CREATE INDEX idx_users_reputation ON Users(reputation_score DESC);
CREATE INDEX idx_users_token_balance ON Users(token_balance);
CREATE INDEX idx_contracts_status ON Contracts(status);
CREATE INDEX idx_requests_offer_status ON Requests(offer_id, status);
CREATE INDEX idx_notifications_user_read ON Notifications(user_id, is_read);

INSERT INTO Users (full_name, email, password_hash, token_balance, reputation_score, review_debt_count) VALUES
('Nguyen Van An', 'an.nv@hust.edu.vn', '$2b$12$eImiTXuWVxfM37uY4JANjQ==', 5, 4.90, 0),
('Tran Thi Binh', 'binh.tt@hust.edu.vn', '$2b$12$eImiTXuWVxfM37uY4JANjQ==', 3, 4.75, 0),
('Le Hoang Cuong', 'cuong.lh@hust.edu.vn', '$2b$12$eImiTXuWVxfM37uY4JANjQ==', 0, 3.80, 1),
('Pham Minh Dung', 'dung.pm@hust.edu.vn', '$2b$12$eImiTXuWVxfM37uY4JANjQ==', 2, 4.20, 0),
('Hoang Thu Ha', 'ha.ht@hust.edu.vn', '$2b$12$eImiTXuWVxfM37uY4JANjQ==', 4, 4.85, 0);

INSERT INTO Mentor_Profile (mentor_id, bio, max_active_classes, is_accepting_students, is_elite_mentor) VALUES
(1, 'Chuyen gia lap trinh C++ va Cau truc du lieu giai thuat.', 3, TRUE, TRUE),
(2, 'Ho tro thiet ke UI/UX va Frontend ReactJS co ban.', 2, TRUE, FALSE),
(5, 'Luyen thi IELTS 7.5+ va giao tiep tieng Anh chuyen nganh IT.', 3, TRUE, TRUE);

INSERT INTO Categories (category_name, description) VALUES
('Lap trinh & Phat trien Web', 'Cac khoa hoc ve C++, Python, SQL, React, Backend'),
('Ngoai ngu', 'Luyen thi IELTS, TOEIC, giao tiep tieng Anh, tieng Nhat'),
('Thiet ke & Do hoa', 'Figma, Photoshop, Premiere, UI/UX'),
('Ky nang mem & Hoc thuat', 'Thuyet trinh, quan ly thoi gian, giai tich, dai so');

INSERT INTO Offers (mentor_id, category_id, title, description, token_cost, duration_days, status) VALUES
(1, 1, 'Huong dan thiet ke Database & Toi uu SQL', 'Thuc hanh thiet ke ERD, chuan hoa bang va danh Index.', 1, 30, 'Available'),
(1, 1, 'Workshop C++ Backend co ban (Mien phi)', 'Chia se kien thuc xay dung REST API voi Crow/Drogon.', 0, 14, 'Available'),
(2, 3, 'Thiet ke giao dien Web voi Figma tu A-Z', 'Huong dan tao Wireframe va Prototype hoan chinh.', 1, 45, 'Available'),
(5, 2, 'Luyen noi tieng Anh phong van IT', 'Thuc hanh tra loi cac cau hoi phong van ky thuat.', 1, 30, 'Full');

INSERT INTO Requests (offer_id, learner_id, message, status) VALUES
(1, 3, 'Minh dang lam do an mon Co so du lieu, mong ban huong dan.', 'Accepted'),
(4, 4, 'Minh chuan bi di thuc tap nen can luyen phong van gap.', 'Accepted'),
(2, 2, 'Cho minh dang ky tham gia workshop C++ nhe.', 'Pending'),
(3, 3, 'Minh muon hoc them ve Figma de lam giao dien.', 'Rejected');

INSERT INTO Contracts (request_id, offer_id, mentor_id, learner_id, status, started_at, completed_at) VALUES
(1, 1, 1, 3, 'Completed', '2026-11-01 09:00:00', '2026-11-30 18:00:00'),
(2, 4, 5, 4, 'Active', '2026-12-05 14:00:00', NULL);

INSERT INTO Reviews (contract_id, reviewer_id, reviewee_id, rating, comment, is_revealed) VALUES
(1, 1, 3, 4, 'Hoc vien tiep thu nhanh, hoan thanh bai tap dung han.', FALSE);

INSERT INTO Token_Transactions (user_id, contract_id, amount, transaction_type) VALUES
(1, NULL, 3, 'Initial_Grant'),
(2, NULL, 3, 'Initial_Grant'),
(3, NULL, 3, 'Initial_Grant'),
(4, NULL, 3, 'Initial_Grant'),
(5, NULL, 3, 'Initial_Grant'),
(3, 1, -1, 'Contract_Spend'),
(1, 1, 1, 'Contract_Earn'),
(4, 2, -1, 'Contract_Spend'),
(5, 2, 1, 'Contract_Earn');

INSERT INTO Reputation_Log (user_id, contract_id, score_change, reason) VALUES
(1, 1, 0.15, 'Hoan thanh xuat sac khoa hoc va nhan danh gia tich cuc'),
(3, 1, -0.20, 'Phat cham tre danh gia sau khi ket thuc hop dong qua 48h');

INSERT INTO Notifications (user_id, content, is_read) VALUES
(3, 'Ban dang no 1 danh gia cho hop dong #1. Vui long hoan tat de mo khoa tinh nang ghep doi.', FALSE),
(1, 'Hoc vien Tran Thi Binh da gui yeu cau tham gia lop Workshop C++ Backend co ban.', FALSE),
(4, 'Yeu cau hoc lop Luyen noi tieng Anh phong van IT cua ban da duoc chap nhan.', TRUE);
