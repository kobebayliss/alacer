#include <chrono>
#include <thread>
#include "BacktestEventHandler.hpp"

void BacktestEventHandler::handleMessage(const char* data, size_t length, SPSCQueue<RawMessage, CAPACITY>& eventQueue) {
	RawMessage* raw;
	while (!(raw = eventQueue.claim())) {
		std::this_thread::yield();
	}
	raw->timestamp = std::chrono::steady_clock::now();
	raw->length = std::min(length, sizeof(raw->data));
	memcpy(raw->data, data, raw->length);
	eventQueue.publish();
}
