#include <atomic>
#include <chrono>
#include <optional>
#include <cstring>
#include <memory.h>
#include <iostream>
#include <fstream>
#include <string>
#include "ixwebsocket/IXWebSocketMessage.h"
#include <rapidjson/document.h>
#include <string_view>
#include "EventHandler.hpp"

static std::optional<OrderState> parseState(std::string_view s) {
	if (s == "NEW") return OrderState::NEW;
	if (s == "PARTIALLY_FILLED") return OrderState::PARTIALLY_FILLED;
	if (s == "FILLED") return OrderState::FILLED;
	if (s == "CANCELED") return OrderState::CANCELED;
	if (s == "REJECTED") return OrderState::REJECTED;
	if (s == "EXPIRED" || s == "EXPIRED_IN_MATCH") return OrderState::EXPIRED;
	return std::nullopt;
}

static std::optional<Side> parseSide(std::string_view s) {
	if (s == "BUY") return Side::BUY;
	if (s == "SELL") return Side::SELL;
	return std::nullopt;
}

namespace EventHandler {
	void handleDepthUpdate(const ix::WebSocketMessagePtr& msg, SPSCQueue<RawMessage, CAPACITY>& eventQueue) {
		if (msg->type != ix::WebSocketMessageType::Message) {
			return;
		}
		RawMessage* raw = eventQueue.claim(); 
		if (!raw) {
			std::cout << "QUEUE FULL: DROPPING MESSAGE.\n";
			return;
		}
		raw->timestamp = std::chrono::steady_clock::now();
		raw->length = std::min(msg->str.size(), sizeof(raw->data));
		memcpy(raw->data, msg->str.data(), raw->length);
		eventQueue.publish();
	}
	void handleUserDataUpdate(const ix::WebSocketMessagePtr& msg, SPSCQueue<OrderUpdate, CAPACITY>& updateQueue, std::ofstream& outputFile) { 
		if (msg->type != ix::WebSocketMessageType::Message) return;
		rapidjson::Document doc;
		doc.Parse(msg->str.c_str());
		if (doc.HasParseError() || !doc.IsObject()) {
			std::cout << "PARSE ERROR WHEN RECIEVING UPDATE\n";
			return;
		}
		if (!doc.HasMember("event") || !doc["event"].IsObject()) return;  // filters subscribe ack etc.
		const rapidjson::Value& eventDetails = doc["event"];
		if (!eventDetails.HasMember("e") || std::string_view(eventDetails["e"].GetString()) != "executionReport") return;

		OrderUpdate* u = updateQueue.claim();  // write straight into the queue slot; only published once fully built
		if (!u) {
			std::cout << "UPDATE QUEUE FULL: DROPPING UPDATE.\n";
			return;
		}
		*u = OrderUpdate{};  // zero the slot so clientOrderId is null-terminated
		const rapidjson::Value& origId = eventDetails["C"];
		const rapidjson::Value& clientOrderId = (origId.IsString() && origId.GetStringLength() > 0) ? origId : eventDetails["c"];
		uint32_t n;
		if (CLIENT_ORDER_ID_LENGTH - 1 <= clientOrderId.GetStringLength()) {
			n = CLIENT_ORDER_ID_LENGTH - 1;
		} else {
			n = clientOrderId.GetStringLength();
		}
		memcpy(u->clientOrderId, clientOrderId.GetString(), n);
		auto side = parseSide(eventDetails["S"].GetString());
		auto state = parseState(eventDetails["X"].GetString());
		if (!side || !state) {
			std::cout << "UNKNOWN EVENT" << u->clientOrderId << '\n';
			return;
		}
		u->side = *side;
		u->newState = *state;
		u->filledPrice = std::stod(eventDetails["L"].GetString());
		u->totalFilledVolume = std::stod(eventDetails["z"].GetString());
		u->timestamp = eventDetails["E"].GetUint64();
		// add to update stream queue (consumed by OMS thread)
		outputFile << u->clientOrderId << '\n' << eventDetails["X"].GetString() << '\n' << u->filledPrice << '\n' << u->totalFilledVolume << '\n' << u->timestamp << std::endl;
		updateQueue.publish();
	}
}
