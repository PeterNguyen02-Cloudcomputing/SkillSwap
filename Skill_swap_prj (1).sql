CREATE DATABASE IF NOT EXISTS skillswap_db
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;

USE skillswap_db;

SET FOREIGN_KEY_CHECKS = 0;
DROP TABLE IF EXISTS Notifications;
DROP TABLE IF EXISTS Reputation_Log;
DROP TABLE IF EXISTS Token_Transactions;
DROP TABLE IF EXISTS Reviews;
DROP TABLE IF EXISTS Contracts;
DROP TABLE IF EXISTS Requests;
DROP TABLE IF EXISTS Offers;
DROP TABLE IF EXISTS Categories;
DROP TABLE IF EXISTS Mentor_Profile;
DROP TABLE IF EXISTS Users;
SET FOREIGN_KEY_CHECKS = 1;

CREATE TABLE Users (
    user_id INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    full_name VARCHAR(100) NOT NULL,
    email VARCHAR(150) NOT NULL UNIQUE,
    password_hash VARCHAR(255) NOT NULL,
    token_balance SMALLINT UNSIGNED NOT NULL DEFAULT 3,
    reputation_score DECIMAL(8, 2) NOT NULL DEFAULT 0.00 CHECK (reputation_score >= 0.00),
    review_debt_count TINYINT(1) NOT NULL DEFAULT 0 CHECK (review_debt_count IN (0, 1)),
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
) ENGINE=InnoDB;

CREATE TABLE Mentor_Profile (
    mentor_id INT UNSIGNED PRIMARY KEY,
    bio VARCHAR(500),
    max_active_classes TINYINT UNSIGNED NOT NULL DEFAULT 3 CHECK (max_active_classes BETWEEN 1 AND 3),
    is_accepting_students TINYINT(1) NOT NULL DEFAULT 1 CHECK (is_accepting_students IN (0, 1)),
    is_elite_mentor TINYINT(1) NOT NULL DEFAULT 0 CHECK (is_elite_mentor IN (0, 1)),
    FOREIGN KEY (mentor_id) REFERENCES Users(user_id) ON DELETE CASCADE
) ENGINE=InnoDB;

CREATE TABLE Categories (
    category_id SMALLINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    category_name VARCHAR(100) NOT NULL UNIQUE,
    description VARCHAR(255)
) ENGINE=InnoDB;

CREATE TABLE Offers (
    offer_id INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    mentor_id INT UNSIGNED NOT NULL,
    category_id SMALLINT UNSIGNED NOT NULL,
    title VARCHAR(150) NOT NULL,
    description VARCHAR(200),
    token_cost TINYINT UNSIGNED NOT NULL DEFAULT 1 CHECK (token_cost IN (0, 1)),
    duration_days SMALLINT UNSIGNED NOT NULL DEFAULT 30 CHECK (duration_days >= 7 AND duration_days < 365),
    status ENUM('Available', 'Full', 'Closed') NOT NULL DEFAULT 'Available',
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (mentor_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    FOREIGN KEY (category_id) REFERENCES Categories(category_id) ON DELETE RESTRICT,
    CHECK (description IS NULL OR CHAR_LENGTH(description) <= 200)
) ENGINE=InnoDB;

CREATE TABLE Requests (
    request_id INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    offer_id INT UNSIGNED NOT NULL,
    learner_id INT UNSIGNED NOT NULL,
    message VARCHAR(300),
    status ENUM('Pending', 'Accepted', 'Rejected', 'Withdrawn') NOT NULL DEFAULT 'Pending',
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (offer_id) REFERENCES Offers(offer_id) ON DELETE CASCADE,
    FOREIGN KEY (learner_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    UNIQUE (offer_id, learner_id)
) ENGINE=InnoDB;

CREATE TABLE Contracts (
    contract_id INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    request_id INT UNSIGNED NOT NULL UNIQUE,
    offer_id INT UNSIGNED NOT NULL,
    mentor_id INT UNSIGNED NOT NULL,
    learner_id INT UNSIGNED NOT NULL,
    status ENUM('Active', 'Awaiting_Review', 'Completed', 'Cancelled') NOT NULL DEFAULT 'Active',
    started_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    completed_at TIMESTAMP NULL,
    pair_low INT UNSIGNED GENERATED ALWAYS AS (LEAST(mentor_id, learner_id)) STORED,
    pair_high INT UNSIGNED GENERATED ALWAYS AS (GREATEST(mentor_id, learner_id)) STORED,
    active_lock_flag TINYINT UNSIGNED GENERATED ALWAYS AS (
        CASE WHEN status IN ('Active', 'Awaiting_Review') THEN 1 ELSE NULL END
    ) STORED,
    FOREIGN KEY (request_id) REFERENCES Requests(request_id) ON DELETE RESTRICT,
    FOREIGN KEY (offer_id) REFERENCES Offers(offer_id) ON DELETE RESTRICT,
    FOREIGN KEY (mentor_id) REFERENCES Users(user_id) ON DELETE RESTRICT,
    FOREIGN KEY (learner_id) REFERENCES Users(user_id) ON DELETE RESTRICT,
    UNIQUE (pair_low, pair_high, active_lock_flag),
    CHECK (mentor_id <> learner_id),
    CHECK (completed_at IS NULL OR completed_at >= started_at)
) ENGINE=InnoDB;

CREATE TABLE Reviews (
    review_id INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    contract_id INT UNSIGNED NOT NULL,
    reviewer_id INT UNSIGNED NOT NULL,
    reviewee_id INT UNSIGNED NOT NULL,
    rating TINYINT UNSIGNED NOT NULL CHECK (rating BETWEEN 1 AND 5),
    comment VARCHAR(500),
    is_revealed TINYINT(1) NOT NULL DEFAULT 0 CHECK (is_revealed IN (0, 1)),
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (contract_id) REFERENCES Contracts(contract_id) ON DELETE CASCADE,
    FOREIGN KEY (reviewer_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    FOREIGN KEY (reviewee_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    UNIQUE (contract_id, reviewer_id),
    CHECK (reviewer_id <> reviewee_id)
) ENGINE=InnoDB;

CREATE TABLE Token_Transactions (
    transaction_id INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    user_id INT UNSIGNED NOT NULL,
    contract_id INT UNSIGNED NULL,
    amount SMALLINT NOT NULL CHECK (amount <> 0),
    transaction_type ENUM('Initial_Grant', 'Contract_Spend', 'Contract_Earn', 'Subsidy', 'Refund') NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (user_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    FOREIGN KEY (contract_id) REFERENCES Contracts(contract_id) ON DELETE SET NULL
) ENGINE=InnoDB;

CREATE TABLE Reputation_Log (
    log_id INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    user_id INT UNSIGNED NOT NULL,
    contract_id INT UNSIGNED NULL,
    score_change DECIMAL(8, 2) NOT NULL,
    reason VARCHAR(255) NOT NULL,
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (user_id) REFERENCES Users(user_id) ON DELETE CASCADE,
    FOREIGN KEY (contract_id) REFERENCES Contracts(contract_id) ON DELETE SET NULL
) ENGINE=InnoDB;

CREATE TABLE Notifications (
    notification_id INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    user_id INT UNSIGNED NOT NULL,
    content VARCHAR(255) NOT NULL,
    is_read TINYINT(1) NOT NULL DEFAULT 0 CHECK (is_read IN (0, 1)),
    created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (user_id) REFERENCES Users(user_id) ON DELETE CASCADE
) ENGINE=InnoDB;

CREATE INDEX idx_offers_feed ON Offers(status, created_at DESC, offer_id DESC);
CREATE INDEX idx_offers_category_feed ON Offers(status, category_id, token_cost, created_at DESC, offer_id DESC);
CREATE INDEX idx_offers_token_feed ON Offers(status, token_cost, created_at DESC, offer_id DESC);
CREATE FULLTEXT INDEX ft_offers_title ON Offers(title);
CREATE INDEX idx_users_reputation ON Users(reputation_score DESC);
CREATE INDEX idx_users_token_balance ON Users(token_balance);
CREATE INDEX idx_contracts_mentor_status ON Contracts(mentor_id, status);
CREATE INDEX idx_contracts_pair_cooldown ON Contracts(pair_low, pair_high, completed_at);
CREATE INDEX idx_requests_offer_status ON Requests(offer_id, status);
CREATE INDEX idx_notifications_user_read ON Notifications(user_id, is_read, created_at DESC, notification_id DESC);

INSERT INTO Users (full_name, email, password_hash, token_balance, reputation_score, review_debt_count) VALUES
('Nguyen Van An', 'an.nv@hust.edu.vn', '$2b$12$eImiTXuWVxfM37uY4JANjQ==', 5, 4.90, 0),
('Tran Thi Binh', 'binh.tt@hust.edu.vn', '$2b$12$eImiTXuWVxfM37uY4JANjQ==', 3, 4.75, 0),
('Le Hoang Cuong', 'cuong.lh@hust.edu.vn', '$2b$12$eImiTXuWVxfM37uY4JANjQ==', 0, 3.80, 1),
('Pham Minh Dung', 'dung.pm@hust.edu.vn', '$2b$12$eImiTXuWVxfM37uY4JANjQ==', 2, 4.20, 0),
('Hoang Thu Ha', 'ha.ht@hust.edu.vn', '$2b$12$eImiTXuWVxfM37uY4JANjQ==', 4, 4.85, 0);

INSERT INTO Mentor_Profile (mentor_id, bio, max_active_classes, is_accepting_students, is_elite_mentor) VALUES
(1, 'Chuyen gia lap trinh C++ va Cau truc du lieu giai thuat.', 3, 1, 1),
(2, 'Ho tro thiet ke UI/UX va Frontend ReactJS co ban.', 2, 1, 0),
(5, 'Luyen thi IELTS 7.5+ va giao tiep tieng Anh chuyen nganh IT.', 3, 1, 1);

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
(1, 1, 3, 4, 'Hoc vien tiep thu nhanh, hoan thanh bai tap dung han.', 0);

INSERT INTO Token_Transactions (user_id, contract_id, amount, transaction_type) VALUES
(1, NULL, 3, 'Initial_Grant'),
(2, NULL, 3, 'Initial_Grant'),
