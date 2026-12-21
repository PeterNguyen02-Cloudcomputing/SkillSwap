USE skillswap_db;

-- Query 1: List students who registered on or after October 1, 2026
SELECT Student_ID, Full_Name, Token, Reputation, Created_At
FROM Users
WHERE Created_At >= '2026-10-01 00:00:00'
ORDER BY Created_At ASC;

-- Query 2: Filter categories related to programming and software development
SELECT Category_ID, Category_Name
FROM Categories
WHERE Category_Name LIKE '%Lap trinh%'
   OR Category_Name LIKE '%Phat trien%';

-- Query 3: List offers currently in Busy or Pending status
SELECT Offer_ID, Mentor_ID, Subject_Name, Price, Status, Created_At
FROM Offers
WHERE Status IN ('Busy', 'Pending')
ORDER BY Status, Created_At DESC;

-- Query 4: Filter token transactions directly generated from learning and teaching
SELECT Txn_ID, Student_ID, Contract_ID, Amount, Type, Created_At
FROM Token_Transactions
WHERE Type IN ('Learn', 'Teach')
ORDER BY Created_At DESC;

-- Query 5: List all reputation penalty records (negative point changes)
SELECT Log_ID, Student_ID, Contract_ID, Points, Reason, Created_At
FROM Reputation_Logs
WHERE Points < 0
ORDER BY Points ASC;

-- Query 6: Filter 5-star reviews along with their weighted scores
SELECT Review_ID, Contract_ID, Rater_ID, Ratee_ID, Weighted_Score, Is_Auto, Submitted_At
FROM Reviews
WHERE Rating = 5
ORDER BY Weighted_Score DESC;

-- Query 7: Display details of all zero-token offers with category name and Elite mentor info
SELECT o.Offer_ID, o.Subject_Name, c.Category_Name,
       u.Full_Name AS Elite_Mentor, u.Reputation, o.Duration_Days, o.Status
FROM Offers o
JOIN Categories c ON o.Category_ID = c.Category_ID
JOIN Users u      ON o.Mentor_ID = u.Student_ID
WHERE o.Price = 0
ORDER BY u.Reputation DESC;

-- Query 8: List zero-token contracts along with subject, mentor, and learner names
SELECT ct.Contract_ID, o.Subject_Name,
       m.Full_Name AS Mentor_Name, l.Full_Name AS Learner_Name,
       ct.Start_Date, ct.End_Date, ct.Status
FROM Contracts ct
JOIN Offers o ON ct.Offer_ID = o.Offer_ID
JOIN Users m  ON ct.Mentor_ID = m.Student_ID
JOIN Users l  ON ct.Learner_ID = l.Student_ID
WHERE ct.Token_Cost = 0
ORDER BY ct.Start_Date DESC;

-- Query 9: View reputation log entries awarding 10.00 points or more with the corresponding subject
SELECT rl.Log_ID, u.Full_Name AS Student_Name, o.Subject_Name,
       rl.Points, rl.Reason, rl.Created_At
FROM Reputation_Logs rl
JOIN Users u      ON rl.Student_ID = u.Student_ID
JOIN Contracts ct ON rl.Contract_ID = ct.Contract_ID
JOIN Offers o     ON ct.Offer_ID = o.Offer_ID
WHERE rl.Points >= 10.00
ORDER BY rl.Points DESC;

-- Query 10: List system-wide notifications not tied to a contract (Elite, Subsidy, New Request)
SELECT n.Notification_ID, u.Student_ID, u.Full_Name,
       n.Type, n.Message, n.Is_Read, n.Created_At
FROM Notifications n
JOIN Users u ON n.Student_ID = u.Student_ID
WHERE n.Contract_ID IS NULL
ORDER BY n.Created_At DESC;

-- Query 11: List auto-generated 5-star reviews or low-rated reviews (3 stars or lower)
SELECT rv.Review_ID, ct.Contract_ID,
       r1.Full_Name AS Rater_Name, r2.Full_Name AS Ratee_Name,
       rv.Rating, rv.Weighted_Score, rv.Is_Auto
FROM Reviews rv
JOIN Contracts ct ON rv.Contract_ID = ct.Contract_ID
JOIN Users r1     ON rv.Rater_ID = r1.Student_ID
JOIN Users r2     ON rv.Ratee_ID = r2.Student_ID
WHERE rv.Is_Auto = TRUE OR rv.Rating <= 3
ORDER BY rv.Rating ASC;

-- Query 12: View mentors with Pending intake status along with their posted offers
SELECT u.Student_ID, u.Full_Name, u.Reputation,
       mp.Student_Intake_Status, o.Subject_Name, o.Duration_Days
FROM Mentor_Profile mp
JOIN Users u  ON mp.Mentor_ID = u.Student_ID
JOIN Offers o ON mp.Mentor_ID = o.Mentor_ID
WHERE mp.Student_Intake_Status = 'Pending'
ORDER BY u.Reputation DESC;

-- Query 13: Find categories that currently have at least one zero-token offer
SELECT Category_ID, Category_Name
FROM Categories
WHERE Category_ID IN (
    SELECT Category_ID FROM Offers WHERE Price = 0
)
ORDER BY Category_ID ASC;

-- Query 14: Find learner-only students who have not created a mentor profile
SELECT Student_ID, Full_Name, Token, Reputation, Review_Debt
FROM Users
WHERE Student_ID NOT IN (SELECT Mentor_ID FROM Mentor_Profile)
ORDER BY Student_ID ASC;

-- Query 15: Summarize students with total logged reputation points of 10.00 or more
SELECT u.Student_ID, u.Full_Name,
       COUNT(rl.Log_ID) AS Total_Logs,
       SUM(rl.Points)   AS Total_Rep_Points
FROM Reputation_Logs rl
JOIN Users u ON rl.Student_ID = u.Student_ID
GROUP BY u.Student_ID, u.Full_Name
HAVING SUM(rl.Points) >= 10.00
ORDER BY Total_Rep_Points DESC;

-- Query 16: Summarize students who have bookmarked 2 or more offers
SELECT u.Student_ID, u.Full_Name,
       COUNT(b.Offer_ID) AS Total_Bookmarked
FROM Bookmarks b
JOIN Users u ON b.Student_ID = u.Student_ID
GROUP BY u.Student_ID, u.Full_Name
HAVING COUNT(b.Offer_ID) >= 2
ORDER BY Total_Bookmarked DESC;