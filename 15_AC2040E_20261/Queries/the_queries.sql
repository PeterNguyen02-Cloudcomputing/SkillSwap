USE skillswap_db;

-- Query 1: List students who hold Top 25% Elite status
SELECT Student_ID, Full_Name, Token, Reputation, Is_Elite
FROM Users
WHERE Is_Elite = TRUE
ORDER BY Reputation DESC;

-- Query 2: Find mentor profiles currently teaching at least 1 active contract
SELECT Mentor_ID, Student_Intake_Status, Active_Contracts, Max_Concurrent, Status_Updated_At
FROM Mentor_Profile
WHERE Active_Contracts >= 1
ORDER BY Status_Updated_At DESC;

-- Query 3: Retrieve offers with a committed duration of 30 days or more
SELECT Offer_ID, Mentor_ID, Subject_Name, Price, Duration_Days, Status
FROM Offers
WHERE Duration_Days >= 30
ORDER BY Duration_Days DESC;

-- Query 4: List declined matching requests along with their response timestamps
SELECT Request_ID, Offer_ID, Learner_ID, Status, Created_At, Responded_At
FROM Requests
WHERE Status = 'Decline'
ORDER BY Responded_At DESC;

-- Query 5: List completed contracts (both course and review finalized)
SELECT Contract_ID, Offer_ID, Mentor_ID, Learner_ID, Token_Cost, Start_Date, End_Date
FROM Contracts
WHERE Status = 'Completed'
ORDER BY End_Date DESC;

-- Query 6: Filter hidden reviews (awaiting partner submission under double-blind review)
SELECT Review_ID, Contract_ID, Rater_ID, Ratee_ID, Rating, Weighted_Score, Submitted_At
FROM Reviews
WHERE Is_Revealed = FALSE
ORDER BY Submitted_At DESC;

-- Query 7: View mentor details along with intake status, active contracts, and offer count
SELECT u.Student_ID, u.Full_Name, u.Reputation, u.Is_Elite,
       mp.Student_Intake_Status, mp.Active_Contracts, mp.Offer_Count
FROM Mentor_Profile mp
JOIN Users u ON mp.Mentor_ID = u.Student_ID
ORDER BY u.Reputation DESC;

-- Query 8: List 1-token offers with category name and mentor contact information
SELECT o.Offer_ID, o.Subject_Name, c.Category_Name,
       u.Full_Name AS Mentor_Name, u.Contact_Info, o.Duration_Days, o.Status
FROM Offers o
JOIN Categories c ON o.Category_ID = c.Category_ID
JOIN Users u      ON o.Mentor_ID = u.Student_ID
WHERE o.Price = 1
ORDER BY o.Created_At DESC;

-- Query 9: Retrieve learning requests approved (Agreed) by mentors
SELECT r.Request_ID, o.Subject_Name,
       m.Full_Name AS Mentor_Name,
       l.Full_Name AS Learner_Name,
       r.Created_At, r.Responded_At
FROM Requests r
JOIN Offers o ON r.Offer_ID = o.Offer_ID
JOIN Users m  ON o.Mentor_ID = m.Student_ID
JOIN Users l  ON r.Learner_ID = l.Student_ID
WHERE r.Status = 'Agree'
ORDER BY r.Responded_At DESC;

-- Query 10: List contracts awaiting review with subject name, participants, and 48-hour deadline
SELECT ct.Contract_ID, o.Subject_Name,
       m.Full_Name AS Mentor_Name, l.Full_Name AS Learner_Name,
       ct.End_Date, ct.Review_Deadline, ct.Review_Status
FROM Contracts ct
JOIN Offers o ON ct.Offer_ID = o.Offer_ID
JOIN Users m  ON ct.Mentor_ID = m.Student_ID
JOIN Users l  ON ct.Learner_ID = l.Student_ID
WHERE ct.Status = 'Awaiting_Review'
ORDER BY ct.Review_Deadline ASC;

-- Query 11: View contract-related token transactions (spending/earning) with subject details
SELECT t.Txn_ID, u.Full_Name AS Student_Name, t.Type, t.Amount,
       ct.Contract_ID, o.Subject_Name, t.Created_At
FROM Token_Transactions t
JOIN Users u      ON t.Student_ID = u.Student_ID
JOIN Contracts ct ON t.Contract_ID = ct.Contract_ID
JOIN Offers o     ON ct.Offer_ID = o.Offer_ID
ORDER BY t.Created_At DESC;

-- Query 12: List 48-hour review reminder and overdue penalty notifications with contract status
SELECT n.Notification_ID, u.Full_Name AS Student_Name, n.Type, n.Message,
       ct.Contract_ID, ct.Status AS Contract_Status, n.Is_Read
FROM Notifications n
JOIN Users u      ON n.Student_ID = u.Student_ID
JOIN Contracts ct ON n.Contract_ID = ct.Contract_ID
WHERE n.Type IN ('REVIEW_REMINDER', 'OVERDUE_PENALTY')
ORDER BY n.Created_At DESC;

-- Query 13: Find offers with a duration longer than the system-wide average
SELECT Offer_ID, Mentor_ID, Subject_Name, Duration_Days, Price
FROM Offers
WHERE Duration_Days > (SELECT AVG(Duration_Days) FROM Offers)
ORDER BY Duration_Days DESC;

-- Query 14: Find students who have received a survival subsidy token from the system
SELECT Student_ID, Full_Name, Token, Reputation, Last_Login
FROM Users
WHERE Student_ID IN (
    SELECT Student_ID FROM Token_Transactions WHERE Type = 'Subsidy'
);

-- Query 15: Summarize mentors who have posted at least 2 offers along with their average duration
SELECT u.Student_ID, u.Full_Name,
       COUNT(o.Offer_ID)             AS Total_Offers,
       ROUND(AVG(o.Duration_Days),1) AS Avg_Duration_Days
FROM Offers o
JOIN Users u ON o.Mentor_ID = u.Student_ID
GROUP BY u.Student_ID, u.Full_Name
HAVING COUNT(o.Offer_ID) >= 2
ORDER BY Total_Offers DESC;

-- Query 16: Count contracts and compute average/max duration per status (for statuses with 4+ contracts)
SELECT Status,
       COUNT(Contract_ID)            AS Total_Contracts,
       ROUND(AVG(Duration_Days), 1)  AS Avg_Duration_Days,
       MAX(Duration_Days)            AS Max_Duration_Days
FROM Contracts
GROUP BY Status
HAVING COUNT(Contract_ID) >= 4
ORDER BY Total_Contracts DESC;