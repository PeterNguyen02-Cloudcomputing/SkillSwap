// run_workers.cpp - Chạy riêng 3 worker để test (chưa cần Crow/Drogon).
// Khi lắp vào app chính, nhóm trưởng chỉ cần:  #include "workers.h"  rồi gọi  startWorkers();  trong main().
#include "workers.h"

int main() {
    mysql_library_init(0, nullptr, nullptr);   // khởi tạo thư viện MySQL trước khi tạo thread
    startWorkers();
    while (true) sleepSeconds(3600);           // giữ chương trình không thoát
}
