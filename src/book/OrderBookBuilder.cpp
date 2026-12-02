#include <cpr/cpr.h>
#include <iostream>
#include "OrderBookBuilder.hpp"

void addToOrderbook(OrderBook& ob, const rapidjson::Value& orders, Side side) {
	for (const auto& order : orders.GetArray()) {
		ob.applyDelta(std::stod(order[0].GetString()), std::stod(order[1].GetString()), side);
	}
}

uint64_t buildInitialOrderbook(OrderBook& ob, std::string& data) {
	if (data[0] == '\0') { // NOT backesting (else we pass the OB initial state)
		cpr::Response r = cpr::Get(
			cpr::Url{"https://testnet.binance.vision/api/v3/depth"},
			cpr::Parameters{
				{"symbol", ob.instrument},
				{"limit", std::to_string(DEPTH)}
			}
		);
		data = r.text;
	}
	rapidjson::Document document;
	document.Parse(data.c_str());

	if (document.HasParseError() || !document.HasMember("bids") || !document.HasMember("asks")) {
		std::cout << "FAILED TO BUILD ORDER BOOK: " << data << '\n';
		return 0;
	}
	addToOrderbook(ob, document["bids"], Side::BUY);
	addToOrderbook(ob, document["asks"], Side::SELL);
	return document["lastUpdateId"].GetUint64();
}

uint64_t buildInitialOrderbook(OrderBook& ob) {
	std::string data;
	return buildInitialOrderbook(ob, data);
}
