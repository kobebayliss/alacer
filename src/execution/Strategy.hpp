#pragma once
#include <atomic>
#include <rapidjson/document.h>
#include "../book/OrderBook.hpp"
#include "../types/RawMessage.hpp"
#include "../types/OrderTypes.hpp"
#include "../types/SPSCQueue.hpp"

bool updateBook(OrderBook &ob, const RawMessage& rawEvent, uint64_t& lastUpdateId);
void strategyLoop(OrderBook& ob, SPSCQueue<RawMessage, CAPACITY>& eventQueue, SPSCQueue<OrderIntent, CAPACITY>& intentQueue, std::atomic<PositionView>& positionView, uint64_t lastUpdateId, std::atomic<bool>& running);
