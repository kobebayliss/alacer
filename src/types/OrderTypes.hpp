#pragma once
#include <cstdint>
#include <functional>
#include <chrono>
#include "Side.hpp"

enum class IntentType : uint8_t { PLACE, CANCEL, CANCEL_ALL };
enum class OrderState : uint8_t { PENDING_NEW, NEW, PARTIALLY_FILLED, FILLED, REJECTED, CANCELED, EXPIRED };
constexpr uint32_t CLIENT_ORDER_ID_LENGTH = 37; // 36 chars for UUID + 1 for null terminator
constexpr double EPSILON = 1e-9;


struct Order {
	double price;
	double volume;
	double filledVolume = 0;
	uint64_t createdTimestamp;
	uint64_t lastUpdateTimestamp;
	Side side;
	OrderState state = OrderState::PENDING_NEW;
	bool cancelRequested = false;
};

struct OrderIntent {
	double price;
	double volume;
	std::chrono::steady_clock::time_point timestamp;
	Side side;
	IntentType type;
};

struct OrderRequest {
	OrderIntent intent;
	char clientOrderId[CLIENT_ORDER_ID_LENGTH];
};

struct OrderUpdate {
	double filledPrice;
	double totalFilledVolume;
	uint64_t timestamp;
	Side side;
	OrderState newState;
	char clientOrderId[CLIENT_ORDER_ID_LENGTH];
};

struct PositionView {
	double quantityHeld;
	double workingBuyQty;
	double workingSellQty;
};
