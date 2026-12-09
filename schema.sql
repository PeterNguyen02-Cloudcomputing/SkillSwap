-- ============================================================
-- SkillSwap - 11 bảng đúng theo file PDF (ERD / Relational)
-- Chạy: mysql -u root -p < schema.sql
-- ============================================================
DROP DATABASE IF EXISTS skillswap;
CREATE DATABASE skillswap CHARACTER SET utf8mb4;
USE skillswap;

-- 1. Users
CREATE TABLE Users (
    User_ID       INT AUTO_INCREMENT PRIMARY KEY,
    Student_ID    VARCHAR(20)  NOT NULL UNIQUE,
    Full_Name     VARCHAR(100) NOT NULL,
    Password_Hash VARCHAR(255) NOT NULL,
    Contact_Info  VARCHAR(200),
    Avatar_URL    VARCHAR(255),
    Token         INT          NOT NULL DEFAULT 3 CHECK (Token >= 0),
    Reputation    DECIMAL(8,2) NOT NULL DEFAULT 0 CHECK (Reputation >= 0),
    Is_Elite      BOOLEAN      NOT NULL DEFAULT FALSE,
    Review_Debt   BOOLEAN      NOT NULL DEFAULT FALSE,
    Last_Login    DATETIME,
    Created_At    DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP
);

-- 2. Mentor_Profile (1-1 với Users)
CREATE TABLE Mentor_Profile (
    Mentor_ID             INT PRIMARY KEY,
    Student_Intake_Status ENUM('Available','Pending','Busy') NOT NULL DEFAULT 'Available',
    Active_Contracts      INT NOT NULL DEFAULT 0,
    Max_Concurrent        INT NOT NULL DEFAULT 3,
    Offer_Count           INT NOT NULL DEFAULT 0,
    Max_Offers            INT NOT NULL DEFAULT 5,
    Status_Updated_At     DATETIME,
    FOREIGN KEY (Mentor_ID) REFERENCES Users(User_ID)
);

-- 3. Categories
CREATE TABLE Categories (
    Category_ID   INT AUTO_INCREMENT PRIMARY KEY,
    Category_Name VARCHAR(50) NOT NULL UNIQUE
);

-- 4. Offers
CREATE TABLE Offers (
    Offer_ID      INT AUTO_INCREMENT PRIMARY KEY,
    Mentor_ID     INT          NOT NULL,
    Category_ID   INT          NOT NULL,
    Subject_Name  VARCHAR(100) NOT NULL,
    Description   VARCHAR(200),                                   -- < 200 ký tự
    Price         INT          NOT NULL CHECK (Price IN (0, 1)),   -- 0 hoặc 1 Token
    Duration_Days INT          NOT NULL CHECK (Duration_Days BETWEEN 7 AND 364),
    Status        ENUM('Available','Pending','Busy') NOT NULL DEFAULT 'Available',
    Created_At    DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (Mentor_ID)   REFERENCES Users(User_ID),
    FOREIGN KEY (Category_ID) REFERENCES Categories(Category_ID)
);

-- 5. Requests (Need Matching)
CREATE TABLE Requests (
    Request_ID   INT AUTO_INCREMENT PRIMARY KEY,
    Offer_ID     INT NOT NULL,
    Learner_ID   INT NOT NULL,
    Status       ENUM('Pending','Agree','Decline') NOT NULL DEFAULT 'Pending',
    Created_At   DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    Responded_At DATETIME,
    UNIQUE (Offer_ID, Learner_ID),                    -- 1 learner chỉ xin 1 lần / 1 offer
    FOREIGN KEY (Offer_ID)   REFERENCES Offers(Offer_ID),
    FOREIGN KEY (Learner_ID) REFERENCES Users(User_ID)
);

-- 6. Bookmarks (bảng trung gian Users - Offers)
CREATE TABLE Bookmarks (
    Bookmark_ID INT AUTO_INCREMENT PRIMARY KEY,
    User_ID     INT NOT NULL,
    Offer_ID    INT NOT NULL,
    Created_At  DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    UNIQUE (User_ID, Offer_ID),
    FOREIGN KEY (User_ID)  REFERENCES Users(User_ID),
    FOREIGN KEY (Offer_ID) REFERENCES Offers(Offer_ID)
);

-- 7. Contracts (1 Request đồng ý -> 1 Contract)
CREATE TABLE Contracts (
    Contract_ID     INT AUTO_INCREMENT PRIMARY KEY,
    Offer_ID        INT NOT NULL,
    Request_ID      INT NOT NULL UNIQUE,              -- quan hệ 1-1 với Requests
    Mentor_ID       INT NOT NULL,
    Learner_ID      INT NOT NULL,
    Token_Cost      INT NOT NULL,
    Start_Date      DATETIME NOT NULL,
    Duration_Days   INT NOT NULL,
    End_Date        DATETIME NOT NULL,
    Status          ENUM('Active','Awaiting_Review','Completed') NOT NULL DEFAULT 'Active',
    Review_Deadline DATETIME,                         -- End_Date + 48 giờ
    Review_Status   ENUM('None','Awaiting_Partner','Done') NOT NULL DEFAULT 'None',
    CHECK (Mentor_ID <> Learner_ID),
    FOREIGN KEY (Offer_ID)   REFERENCES Offers(Offer_ID),
    FOREIGN KEY (Request_ID) REFERENCES Requests(Request_ID),
    FOREIGN KEY (Mentor_ID)  REFERENCES Users(User_ID),
    FOREIGN KEY (Learner_ID) REFERENCES Users(User_ID)
);

-- 8. Reviews (Double-Blind: Is_Revealed = FALSE cho tới khi cả 2 đã chấm)
CREATE TABLE Reviews (
    Review_ID          INT AUTO_INCREMENT PRIMARY KEY,
    Contract_ID        INT NOT NULL,
    Rater_ID           INT NOT NULL,                  -- người chấm
    Ratee_ID           INT NOT NULL,                  -- người được chấm
    Rating             INT NOT NULL CHECK (Rating BETWEEN 1 AND 5),
    Rater_Rep_Snapshot DECIMAL(8,2) NOT NULL DEFAULT 0,
    Weighted_Score     DECIMAL(8,2) NOT NULL DEFAULT 0,
    Is_Revealed        BOOLEAN NOT NULL DEFAULT FALSE,
    Is_Auto            BOOLEAN NOT NULL DEFAULT FALSE, -- TRUE = hệ thống tự chấm 5 sao
    Submitted_At       DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    UNIQUE (Contract_ID, Rater_ID),                   -- mỗi người chấm 1 lần / hợp đồng
    FOREIGN KEY (Contract_ID) REFERENCES Contracts(Contract_ID),
    FOREIGN KEY (Rater_ID)    REFERENCES Users(User_ID),
    FOREIGN KEY (Ratee_ID)    REFERENCES Users(User_ID)
);

-- 9. Token_Transactions (sổ cái Token)
CREATE TABLE Token_Transactions (
    Txn_ID      INT AUTO_INCREMENT PRIMARY KEY,
    User_ID     INT NOT NULL,
    Contract_ID INT NULL,                             -- Initial / Subsidy thì không có hợp đồng
    Amount      INT NOT NULL,                         -- +cộng, -trừ
    Type        ENUM('Initial','Learn','Teach','Subsidy') NOT NULL,
    Created_At  DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (User_ID)     REFERENCES Users(User_ID),
    FOREIGN KEY (Contract_ID) REFERENCES Contracts(Contract_ID)
);

-- 10. Reputation_Log (nhật ký cộng/trừ uy tín)
CREATE TABLE Reputation_Log (
    Log_ID      INT AUTO_INCREMENT PRIMARY KEY,
    User_ID     INT NOT NULL,
    Contract_ID INT NULL,
    Points      DECIMAL(8,2) NOT NULL,
    Reason      VARCHAR(100),
    Created_At  DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (User_ID)     REFERENCES Users(User_ID),
    FOREIGN KEY (Contract_ID) REFERENCES Contracts(Contract_ID)
);

-- 11. Notifications
CREATE TABLE Notifications (
    Notification_ID INT AUTO_INCREMENT PRIMARY KEY,
    User_ID         INT NOT NULL,
    Contract_ID     INT NULL,
    Type            VARCHAR(30) NOT NULL,
    Message         VARCHAR(255),
    Is_Read         BOOLEAN NOT NULL DEFAULT FALSE,
    Created_At      DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (User_ID)     REFERENCES Users(User_ID),
    FOREIGN KEY (Contract_ID) REFERENCES Contracts(Contract_ID)
);
