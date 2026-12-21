USE skillswap_db;

-- Query 1: Retrieve the 10 most recent available offers
SELECT Offer_ID, Mentor_ID, Subject_Name, Price, Duration_Days, Created_At
FROM Offers
WHERE Status = 'Available'
ORDER BY Created_At DESC
LIMIT 10 OFFSET 0;

-- Query 2: Filter available zero-token (free) offers
SELECT Offer_ID, Mentor_ID, Subject_Name, Duration_Days, Created_At
FROM Offers
WHERE Price = 0 AND Status = 'Available';

-- Query 3: Find students with 0 tokens who were active within the last 30 days
SELECT Student_ID, Full_Name, Token, Last_Login
FROM Users
WHERE Token = 0
  AND Last_Login >= DATE_SUB(NOW(), INTERVAL 30 DAY);

-- Query 4: List students who currently have a review debt
SELECT Student_ID, Full_Name, Reputation, Review_Debt
FROM Users
WHERE Review_Debt = TRUE;

-- Query 5: Scan contracts awaiting review that have passed their review deadline
SELECT Contract_ID, Mentor_ID, Learner_ID, End_Date, Review_Deadline, Review_Status
FROM Contracts
WHERE Status = 'Awaiting_Review'
  AND Review_Deadline < NOW();

-- Query 6: Retrieve the latest unread notifications
SELECT Notification_ID, Student_ID, Type, Message, Created_At
FROM Notifications
WHERE Is_Read = FALSE
ORDER BY Created_At DESC;

-- Query 7: Display available offer details with mentor name, Elite status, reputation, and category name
SELECT o.Offer_ID, o.Subject_Name, c.Category_Name,
       u.Full_Name AS Mentor_Name, u.Reputation, u.Is_Elite,
       o.Price, o.Duration_Days
FROM Offers o
JOIN Users u      ON o.Mentor_ID = u.Student_ID
JOIN Categories c ON o.Category_ID = c.Category_ID
WHERE o.Status = 'Available'
ORDER BY u.Reputation DESC, o.Created_At DESC;

-- Query 8: List pending learning requests with subject, mentor, and learner details
SELECT r.Request_ID, o.Subject_Name,
       m.Full_Name AS Mentor_Name,
       l.Student_ID AS Learner_ID, l.Full_Name AS Learner_Name,
       r.Created_At
FROM Requests r
JOIN Offers o ON r.Offer_ID = o.Offer_ID
JOIN Users m  ON o.Mentor_ID = m.Student_ID
JOIN Users l  ON r.Learner_ID = l.Student_ID
WHERE r.Status = 'Pending'
ORDER BY r.Created_At DESC;

-- Query 9: Retrieve active contracts along with contact information for both mentor and learner
SELECT ct.Contract_ID, o.Subject_Name,
       m.Full_Name AS Mentor_Name, m.Contact_Info AS Mentor_Contact,
       l.Full_Name AS Learner_Name, l.Contact_Info AS Learner_Contact,
       ct.Start_Date, ct.End_Date
FROM Contracts ct
JOIN Offers o ON ct.Offer_ID = o.Offer_ID
JOIN Users m  ON ct.Mentor_ID = m.Student_ID
JOIN Users l  ON ct.Learner_ID = l.Student_ID
WHERE ct.Status = 'Active'
ORDER BY ct.End_Date ASC;

-- Query 10: List offers bookmarked by students along with category and price details
SELECT b.Student_ID, u.Full_Name AS Student_Name,
       o.Offer_ID, o.Subject_Name, c.Category_Name, o.Price, b.Created_At
FROM Bookmarks b
JOIN Users u      ON b.Student_ID = u.Student_ID
JOIN Offers o     ON b.Offer_ID = o.Offer_ID
JOIN Categories c ON o.Category_ID = c.Category_ID
ORDER BY b.Created_At DESC;

-- Query 11: View revealed double-blind reviews with subject name and weighted score
SELECT rv.Review_ID, ct.Contract_ID, o.Subject_Name,
       r1.Full_Name AS Rater_Name, r2.Full_Name AS Ratee_Name,
       rv.Rating, rv.Weighted_Score, rv.Is_Auto
FROM Reviews rv
JOIN Contracts ct ON rv.Contract_ID = ct.Contract_ID
JOIN Offers o     ON ct.Offer_ID = o.Offer_ID
JOIN Users r1     ON rv.Rater_ID = r1.Student_ID
JOIN Users r2     ON rv.Ratee_ID = r2.Student_ID
WHERE rv.Is_Revealed = TRUE
ORDER BY rv.Submitted_At DESC;

-- Query 12: View reputation change history (LEFT JOIN to retain system logs without a contract)
SELECT rl.Log_ID, rl.Student_ID, u.Full_Name,
       rl.Contract_ID, ct.Status AS Contract_Status,
       rl.Points, rl.Reason, rl.Created_At
FROM Reputation_Logs rl
JOIN Users u          ON rl.Student_ID = u.Student_ID
LEFT JOIN Contracts ct ON rl.Contract_ID = ct.Contract_ID
ORDER BY rl.Created_At DESC;

-- Query 13: Find students whose reputation is higher than the system-wide average
SELECT Student_ID, Full_Name, Reputation, Is_Elite
FROM Users
WHERE Reputation > (SELECT AVG(Reputation) FROM Users)
ORDER BY Reputation DESC;

-- Query 14: Find mentors in Mentor_Profile who currently have no active contracts
SELECT Student_ID, Full_Name, Reputation, Contact_Info
FROM Users
WHERE Student_ID IN (SELECT Mentor_ID FROM Mentor_Profile)
  AND Student_ID NOT IN (
      SELECT Mentor_ID FROM Contracts WHERE Status = 'Active'
  )
ORDER BY Reputation DESC;

-- Query 15: Find offers that have been bookmarked by at least 2 students
SELECT o.Offer_ID, o.Subject_Name, COUNT(b.Student_ID) AS Total_Bookmarks
FROM Offers o
JOIN Bookmarks b ON o.Offer_ID = b.Offer_ID
GROUP BY o.Offer_ID, o.Subject_Name
HAVING COUNT(b.Student_ID) >= 2
ORDER BY Total_Bookmarks DESC;

-- Query 16: Find students with at least 2 token transactions and a net token change of 4 or more
SELECT u.Student_ID, u.Full_Name,
       COUNT(t.Txn_ID) AS Total_Transactions,
       SUM(t.Amount)   AS Net_Token_Change
FROM Users u
JOIN Token_Transactions t ON u.Student_ID = t.Student_ID
GROUP BY u.Student_ID, u.Full_Name
HAVING COUNT(t.Txn_ID) >= 2 AND SUM(t.Amount) >= 4
ORDER BY Net_Token_Change DESC;