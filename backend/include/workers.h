#pragma once

namespace skillswap {

constexpr int WORKER_SLEEP_SECONDS = 60;
constexpr int REVIEW_HOURS         = 48;
constexpr int SURVIVAL_DAYS        = 30;

void checkExpiredContracts();
void punishLateReviewers();
void giveSurvivalToken();
void updateEliteRank();

void startWorkers();
void stopWorkers();

} // namespace skillswap