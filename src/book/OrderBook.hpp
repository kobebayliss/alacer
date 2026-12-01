#pragma once
#include <chrono>
#include <vector>
#include <map>
#include <mutex>
#include <string>
#include <atomic>
#include "../types/PriceLevel.hpp"
#include "../types/Side.hpp"

const size_t DEPTH = 1000;

typedef std::map<double, PriceLevel> prices_map;
class OrderBook {
	mutable std::mutex mtx;
	prices_map buy_orders;
	prices_map sell_orders;

public:
	std::string instrument;
	std::atomic<bool> updated;
	std::atomic<std::chrono::steady_clock::time_point> lastUpdateTime;

	explicit OrderBook(std::string instrument);
	// rule of 5 functions
	~OrderBook();
	OrderBook (const OrderBook& other);
	OrderBook& operator=(const OrderBook& other);
	OrderBook (OrderBook&& other) noexcept;
	OrderBook& operator=(OrderBook&& other) noexcept;

	// O(log n)
	void apply_delta(double price, double quantity, Side side);

	// O(1)
	std::pair<double, double> get_top_level(Side side) const;

	// O(k)
	std::pair<std::vector<std::pair<double, double>>, double> get_top_k_levels(size_t k, Side side) const;

	// O(log n) - can be made O(1)
	double get_volume_at_price(double price, Side side) const;

	// O(1)
	void notify_update(const std::chrono::steady_clock::time_point& updateTime);

	// O(1)
	void clear();
};
