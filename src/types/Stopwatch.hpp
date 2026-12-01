#pragma once
#include <chrono>

struct Stopwatch {
	std::chrono::time_point<std::chrono::steady_clock> startTime;
	bool running = false;

	void start() {
		if (!running) {
			startTime = std::chrono::steady_clock::now();
			running = true;
		}
	}
	uint64_t stop() {
		if (running) {
			running = false;
			return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startTime).count();	
		} else {
			return 0;
		}
	}
};
