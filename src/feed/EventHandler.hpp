#pragma once
#include <chrono>
#include <ixwebsocket/IXWebSocket.h>
#include "../types/SPSCQueue.hpp"
#include "../types/RawMessage.hpp"
#include "../types/OrderTypes.hpp"
#include "../types/Stopwatch.hpp"

namespace EventHandler {
	void handleDepthUpdate(const ix::WebSocketMessagePtr& msg, SPSCQueue<RawMessage, CAPACITY>& eventQueue);
	void handleUserDataUpdate(const ix::WebSocketMessagePtr& msg, SPSCQueue<OrderUpdate, CAPACITY>& updateQueue, std::ofstream& outputFile, Stopwatch& benchmarkClock);
}
