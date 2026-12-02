#include "Strategy.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <iostream>
#include "../book/OrderBookBuilder.hpp"

constexpr double MAX_POSITION = 0.4;
constexpr double IMB_THRESHOLD = 0.6;
constexpr double MIN_DEPTH = 0.5;
constexpr double LIQ_FRACTION = 0.5;
constexpr double QTY_STEP = 0.00001;
constexpr double MIN_NOTIONAL = 5.0;
constexpr double MIN_DIFF = 0.02;
constexpr double MIN_ORDER_QTY = 0.001;

enum class Regime : uint8_t { BULLISH, NEUTRAL, BEARISH };

bool updateBook(OrderBook &ob, const RawMessage& rawEvent, uint64_t& lastUpdateId) {
	rapidjson::Document document;
	document.Parse(rawEvent.data, rawEvent.length);
	if (document.HasParseError() || !document.IsObject()) {
		std::cout << "parse error or unexpected shape\n";
		return false;
	}
	if (!document.HasMember("U") || !document.HasMember("u") ||
	    !document.HasMember("b") || !document.HasMember("a")) {
		std::cout << "missing expected fields\n";
		return false;
	}
	uint64_t U = document["U"].GetUint64();
	uint64_t u = document["u"].GetUint64();
	if (u < lastUpdateId + 1) return false;  // whole event is outdated
	if (U > lastUpdateId + 1) {
		std::cerr << "GAP DETECTED: expected U = " << lastUpdateId + 1 << ", got U = " << U << '\n';
		std::exit(1);
	}
	addToOrderbook(ob, document["b"], Side::BUY);
	addToOrderbook(ob, document["a"], Side::SELL);
	lastUpdateId = u;
	return true;
}

void strategyLoop(OrderBook &ob, SPSCQueue<RawMessage, CAPACITY> &eventQueue, SPSCQueue<OrderIntent, CAPACITY>& intentQueue, std::atomic<PositionView>& positionView, uint64_t lastUpdateId, std::atomic<bool> &running) {
	Regime regime = Regime::NEUTRAL;
	while (running) {
		bool changed = false;
		std::chrono::steady_clock::time_point timestamp;
		while (RawMessage* event = eventQueue.front()) {
			if (updateBook(ob, *event, lastUpdateId)) {
				changed = true;
			}
			timestamp = event->timestamp;
			eventQueue.pop();
		}
		if (!changed) continue;

		const size_t k = 5;
		auto topKBids = ob.getTopKLevels(k, Side::BUY);
		auto topKAsks = ob.getTopKLevels(k, Side::SELL);
		if (topKBids.first.empty() || topKAsks.first.empty()) continue;
		double bidVolume = topKBids.second;
		double askVolume = topKAsks.second;
		double depth = bidVolume + askVolume;
		PositionView snapshot = positionView.load(std::memory_order_acquire);
		if (depth < MIN_DEPTH) continue;

		double imbalance = (bidVolume - askVolume) / depth;
		double targetPosition;
		if (imbalance > IMB_THRESHOLD) {
			const double signalStrength = (imbalance - IMB_THRESHOLD) / (1.0 - IMB_THRESHOLD);
			targetPosition = MAX_POSITION * signalStrength;
			if (regime != Regime::BULLISH) {
				if (snapshot.workingSellQty > EPSILON) {
					if (OrderIntent* slot = intentQueue.claim()) {
						*slot = OrderIntent{0, 0, timestamp, Side::SELL, IntentType::CANCEL};
						intentQueue.publish();
					} else {
						std::cout << "QUEUE FULL: DROPPING ORDER.\n";
					}
				}
			}
			regime = Regime::BULLISH;
		} else if (imbalance < -IMB_THRESHOLD) {
			targetPosition = 0;
			if (regime != Regime::BEARISH) {
				if (snapshot.workingBuyQty > EPSILON) {
					if (OrderIntent* slot = intentQueue.claim()) {
						*slot = OrderIntent{0, 0, timestamp, Side::BUY, IntentType::CANCEL};
						intentQueue.publish();
					} else {
						std::cout << "QUEUE FULL: DROPPING ORDER.\n";
					}
				}
			}
			regime = Regime::BEARISH;
		} else {
			regime = Regime::NEUTRAL;
			continue;
		}

		const double exposure = snapshot.quantityHeld + snapshot.workingBuyQty;
		const double diff = targetPosition - exposure;
		if (diff > MIN_DIFF) {
			const double price = topKBids.first[0].first;
			// determines qty to buy whilst ensuring we dont walk the book by comparing top ask qty
			double qty = std::min({diff, topKAsks.first[0].second * LIQ_FRACTION});
			qty = std::floor(qty / QTY_STEP + EPSILON) * QTY_STEP;
			if (qty < MIN_ORDER_QTY || qty * price < MIN_NOTIONAL) continue;
			if (OrderIntent* slot = intentQueue.claim()) {
				*slot = OrderIntent{price, qty, timestamp, Side::BUY, IntentType::PLACE};
				intentQueue.publish();
			} else {
				std::cout << "QUEUE FULL: DROPPING ORDER.\n";
			}
		} else if (diff < -MIN_DIFF) {
			const double sellable = snapshot.quantityHeld - snapshot.workingSellQty;
			const double price = topKAsks.first[0].first;
			// determines qty to sell whilst ensuring we dont walk the book by comparing top bid qty
			double qty = std::min({-diff, sellable, topKBids.first[0].second * LIQ_FRACTION});
			qty = std::floor(qty / QTY_STEP + EPSILON) * QTY_STEP;
			if (qty < MIN_ORDER_QTY || qty * price < MIN_NOTIONAL) continue;
			if (OrderIntent* slot = intentQueue.claim()) {
				*slot = OrderIntent{price, qty, timestamp, Side::SELL, IntentType::PLACE};
				intentQueue.publish();
			} else {
				std::cout << "QUEUE FULL: DROPPING ORDER.\n";
			}
		}
		std::cout << "imb=" << imbalance << "\ndepth=" << depth << "\ntarget position=" << targetPosition << '\n';
	}
}
