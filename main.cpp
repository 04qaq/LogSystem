#include "libs/log.h"
#include <thread>
#include <chrono>
#include <iostream>

int main() {
    using namespace sunshine;

    auto &mgr = LogManager::GetInstance();
    std::string cfg = "config.yaml";

    if (!mgr.loadConfigFromFile(cfg)) {
        std::cout << "initial load failed, continue with defaults" << std::endl;
    } else {
        std::cout << "loaded config: " << cfg << std::endl;
    }

    mgr.startWatch(cfg, std::chrono::milliseconds(1000));

    auto logger = mgr.getLogger("root");

    for (int i = 0; i < 200; ++i) {
        LOG_INFO(logger) << "stream-style hello i=" << i;
        LOG_FMT_INFO(logger, "printf-style hello i=%d", i);
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    mgr.stopWatch();
    return 0;
}
