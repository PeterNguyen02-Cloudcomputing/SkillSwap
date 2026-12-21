-- ============================================================
-- SKILLSWAP DATABASE SCHEMA (MySQL 8.0)
-- Khớp 100% với ER Model & Relational Diagram (11 bảng, PK = Student_ID)
-- ============================================================
DROP DATABASE IF EXISTS skillswap_db;
CREATE DATABASE skillswap_db
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;
USE skillswap_db;

-- 1. Users
CREATE TABLE Users (
    Student_ID    VARCHAR(10)  PRIMARY KEY,
    Full_Name     VARCHAR(50)  NOT NULL,
    Password_Hash VARCHAR(255) NOT NULL,
    Contact_Info  VARCHAR(200) NOT NULL,
    Avatar_URL    VARCHAR(255),
    Token         INT          NOT NULL DEFAULT 3 CHECK (Token >= 0),
    Reputation    DECIMAL(8,2) NOT NULL DEFAULT 0.00 CHECK (Reputation >= 0.00),
    Is_Elite      BOOLEAN      NOT NULL DEFAULT FALSE,
    Review_Debt   BOOLEAN      NOT NULL DEFAULT FALSE,
    Last_Login    DATETIME,
    Created_At    DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP
) ENGINE=InnoDB;

-- 2. Mentor_Profile (1-1 với Users)
CREATE TABLE Mentor_Profile (
    Mentor_ID             VARCHAR(10) PRIMARY KEY,
    Student_Intake_Status ENUM('Available','Pending','Busy') NOT NULL DEFAULT 'Available',
    Active_Contracts      INT NOT NULL DEFAULT 0,
    Max_Concurrent        INT NOT NULL DEFAULT 3,
    Offer_Count           INT NOT NULL DEFAULT 0,
    Max_Offers            INT NOT NULL DEFAULT 5,
    Status_Updated_At     DATETIME,
    CHECK (Active_Contracts >= 0 AND Active_Contracts <= Max_Concurrent),
    CHECK (Offer_Count >= 0 AND Offer_Count <= Max_Offers),
    FOREIGN KEY (Mentor_ID) REFERENCES Users(Student_ID) ON DELETE CASCADE
) ENGINE=InnoDB;

-- 3. Categories
CREATE TABLE Categories (
    Category_ID   INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    Category_Name VARCHAR(50) NOT NULL UNIQUE
) ENGINE=InnoDB;

-- 4. Offers
CREATE TABLE Offers (
    Offer_ID      INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    Mentor_ID     VARCHAR(10)       NOT NULL,
    Category_ID   INT UNSIGNED      NOT NULL,
    Subject_Name  VARCHAR(100)      NOT NULL,
    Description   VARCHAR(200),
    Price         TINYINT UNSIGNED  NOT NULL DEFAULT 1 CHECK (Price IN (0, 1)),
    Duration_Days SMALLINT UNSIGNED NOT NULL CHECK (Duration_Days BETWEEN 7 AND 364),
    Status        ENUM('Available','Pending','Busy') NOT NULL DEFAULT 'Available',
    Created_At    DATETIME          NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (Mentor_ID)   REFERENCES Users(Student_ID),
    FOREIGN KEY (Category_ID) REFERENCES Categories(Category_ID)
) ENGINE=InnoDB;

-- 5. Bookmarks (Quan hệ N:N giữa Users và Offers, khóa chính kép)
CREATE TABLE Bookmarks (
    Student_ID VARCHAR(10)  NOT NULL,
    Offer_ID   INT UNSIGNED NOT NULL,
    Created_At DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (Student_ID, Offer_ID),
    FOREIGN KEY (Student_ID) REFERENCES Users(Student_ID) ON DELETE CASCADE,
    FOREIGN KEY (Offer_ID)   REFERENCES Offers(Offer_ID)  ON DELETE CASCADE
) ENGINE=InnoDB;

-- 6. Requests (Need Matching)
CREATE TABLE Requests (
    Request_ID   INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    Offer_ID     INT UNSIGNED NOT NULL,
    Learner_ID   VARCHAR(10)  NOT NULL,
    Status       ENUM('Pending','Agree','Decline') NOT NULL DEFAULT 'Pending',
    Created_At   DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    Responded_At DATETIME,
    UNIQUE (Offer_ID, Learner_ID),
    FOREIGN KEY (Offer_ID)   REFERENCES Offers(Offer_ID),
    FOREIGN KEY (Learner_ID) REFERENCES Users(Student_ID)
) ENGINE=InnoDB;

-- 7. Contracts (1 Request Agree -> 1 Contract)
CREATE TABLE Contracts (
    Contract_ID     INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    Offer_ID        INT UNSIGNED      NOT NULL,
    Request_ID      INT UNSIGNED      NOT NULL UNIQUE,
    Mentor_ID       VARCHAR(10)       NOT NULL,
    Learner_ID      VARCHAR(10)       NOT NULL,
    Token_Cost      TINYINT UNSIGNED  NOT NULL CHECK (Token_Cost IN (0, 1)),
    Start_Date      DATETIME          NOT NULL,
    Duration_Days   SMALLINT UNSIGNED NOT NULL CHECK (Duration_Days BETWEEN 7 AND 364),
    End_Date        DATETIME          NOT NULL,
    Status          ENUM('Active','Awaiting_Review','Completed') NOT NULL DEFAULT 'Active',
    Review_Deadline DATETIME,
    Review_Status   ENUM('None','Awaiting_Partner','Done') NOT NULL DEFAULT 'None',
    CHECK (Mentor_ID <> Learner_ID),
    CHECK (End_Date > Start_Date),
    FOREIGN KEY (Offer_ID)   REFERENCES Offers(Offer_ID),
    FOREIGN KEY (Request_ID) REFERENCES Requests(Request_ID),
    FOREIGN KEY (Mentor_ID)  REFERENCES Users(Student_ID),
    FOREIGN KEY (Learner_ID) REFERENCES Users(Student_ID)
) ENGINE=InnoDB;

-- 8. Reviews (Double-Blind Review)
CREATE TABLE Reviews (
    Review_ID          INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    Contract_ID        INT UNSIGNED     NOT NULL,
    Rater_ID           VARCHAR(10)      NOT NULL,
    Ratee_ID           VARCHAR(10)      NOT NULL,
    Rating             TINYINT UNSIGNED NOT NULL CHECK (Rating BETWEEN 1 AND 5),
    Rater_Rep_Snapshot DECIMAL(8,2)     NOT NULL DEFAULT 0.00,
    Weighted_Score     DECIMAL(8,2)     NOT NULL DEFAULT 0.00,
    Is_Revealed        BOOLEAN          NOT NULL DEFAULT FALSE,
    Is_Auto            BOOLEAN          NOT NULL DEFAULT FALSE,
    Submitted_At       DATETIME         NOT NULL DEFAULT CURRENT_TIMESTAMP,
    UNIQUE (Contract_ID, Rater_ID),
    CHECK (Rater_ID <> Ratee_ID),
    FOREIGN KEY (Contract_ID) REFERENCES Contracts(Contract_ID),
    FOREIGN KEY (Rater_ID)    REFERENCES Users(Student_ID),
    FOREIGN KEY (Ratee_ID)    REFERENCES Users(Student_ID)
) ENGINE=InnoDB;

-- 9. Token_Transactions
CREATE TABLE Token_Transactions (
    Txn_ID      INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    Student_ID  VARCHAR(10)  NOT NULL,
    Contract_ID INT UNSIGNED NULL,
    Amount      INT          NOT NULL CHECK (Amount <> 0),
    Type        ENUM('Initial','Learn','Teach','Subsidy') NOT NULL,
    Created_At  DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (Student_ID)  REFERENCES Users(Student_ID),
    FOREIGN KEY (Contract_ID) REFERENCES Contracts(Contract_ID)
) ENGINE=InnoDB;

-- 10. Reputation_Logs
CREATE TABLE Reputation_Logs (
    Log_ID      INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    Student_ID  VARCHAR(10)  NOT NULL,
    Contract_ID INT UNSIGNED NULL,
    Points      DECIMAL(8,2) NOT NULL,
    Reason      VARCHAR(100),
    Created_At  DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (Student_ID)  REFERENCES Users(Student_ID),
    FOREIGN KEY (Contract_ID) REFERENCES Contracts(Contract_ID)
) ENGINE=InnoDB;

-- 11. Notifications
CREATE TABLE Notifications (
    Notification_ID INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    Student_ID      VARCHAR(10)  NOT NULL,
    Contract_ID     INT UNSIGNED NULL,
    Type            VARCHAR(30)  NOT NULL,
    Message         VARCHAR(255),
    Is_Read         BOOLEAN      NOT NULL DEFAULT FALSE,
    Created_At      DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (Student_ID)  REFERENCES Users(Student_ID),
    FOREIGN KEY (Contract_ID) REFERENCES Contracts(Contract_ID)
) ENGINE=InnoDB;

-- ============================================================
-- INDEXES (Tối ưu Skill Feed, Workers & Anti-Collusion)
-- ============================================================
CREATE INDEX idx_offers_feed        ON Offers(Status, Category_ID, Price, Created_At DESC);
CREATE INDEX idx_users_reputation   ON Users(Reputation DESC);
CREATE INDEX idx_contracts_worker   ON Contracts(Status, End_Date, Review_Deadline);
CREATE INDEX idx_contracts_pair     ON Contracts(Mentor_ID, Learner_ID, Status);
CREATE INDEX idx_notifications_user ON Notifications(Student_ID, Is_Read, Created_At DESC);