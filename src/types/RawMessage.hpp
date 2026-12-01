#pragma once
#include <chrono>
#include <cstdint>
#include <functional>

struct RawMessage {
	std::chrono::steady_clock::time_point timestamp;
	uint64_t length;
	char data[131072];
};

