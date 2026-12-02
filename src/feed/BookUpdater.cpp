#include <iostream>
#include <sys/types.h>
#include <fstream>
#include "BookUpdater.hpp"

uint64_t bookUpdater(SPSCQueue<RawMessage, CAPACITY> &eventQueue, OrderBook &ob, std::atomic<bool> &running, uint64_t lastUpdateId, std::ofstream* outputFile) {
	uint64_t consumed = 0;
	while (running) {
		auto raw = eventQueue.tryPop();
		if (!raw) {  // eventQueue is empty
			continue;
		}
		++consumed;
		if (outputFile) *outputFile << std::string_view(raw->data, raw->length) << '\n';

		rapidjson::Document document;
		document.Parse(raw->data, raw->length);
		if (document.HasParseError() || !document.IsObject()) {
		    std::cout << "parse error or unexpected shape\n";
		    continue;
		}
		if (!document.HasMember("U") || !document.HasMember("u") ||
		    !document.HasMember("b") || !document.HasMember("a")) {
		    std::cout << "missing expected fields\n";
		    continue;
		}
		uint64_t U = document["U"].GetUint64();
		uint64_t u = document["u"].GetUint64();
		if (u < lastUpdateId + 1) continue;  // whole event is outdated
		if (U > lastUpdateId + 1) {
			std::cerr << "GAP DETECTED: expected U = " << lastUpdateId + 1 << ", got U = " << U << '\n';
			std::exit(1);
		}
		addToOrderbook(ob, document["b"], Side::BUY);
		addToOrderbook(ob, document["a"], Side::SELL);
		lastUpdateId = u;
		// notify strategy thread of book update
		ob.notifyUpdate(raw->timestamp);
	}
	return consumed;
}

void addToOrderbook(OrderBook& ob, const rapidjson::Value& orders, Side side) {
	for (const auto& order : orders.GetArray()) {
		ob.applyDelta(std::stod(order[0].GetString()), std::stod(order[1].GetString()), side);
	}
}
