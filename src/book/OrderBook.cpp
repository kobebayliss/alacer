#include <atomic>
#include <format>
#include <mutex>
#include <stdexcept>
#include <utility>
#include "OrderBook.hpp"

OrderBook::OrderBook(std::string instrument) : instrument(std::move(instrument)), updated(false) {};
OrderBook::~OrderBook() = default;

OrderBook::OrderBook(const OrderBook& other) {
	std::lock_guard lock(other.mtx);
	buyOrders = other.buyOrders;
	sellOrders = other.sellOrders;
	instrument = other.instrument;
}

OrderBook& OrderBook::operator=(const OrderBook& other) {
	if (this == &other) return *this;
	std::scoped_lock lock(mtx, other.mtx);
	buyOrders = other.buyOrders;
	sellOrders = other.sellOrders;
	instrument = other.instrument;
	return *this;
}

OrderBook::OrderBook(OrderBook&& other) noexcept {
	std::lock_guard lock(other.mtx);
	buyOrders = std::move(other.buyOrders);
	sellOrders = std::move(other.sellOrders);
	instrument = std::move(other.instrument);
}

OrderBook& OrderBook::operator=(OrderBook&& other) noexcept {
	if (this == &other) return *this;
	std::scoped_lock lock(this->mtx, other.mtx);
	buyOrders = std::move(other.buyOrders);
	sellOrders = std::move(other.sellOrders);
	instrument = std::move(other.instrument);
	return *this;
}

void OrderBook::applyDelta(double price, double volume, Side side) {
	pricesMap& map = (side == Side::BUY) ? buyOrders : sellOrders;
	std::lock_guard<std::mutex> lock(mtx);
	auto it = map.find(price);
	if (volume == 0.0) {
		if (it != map.end()) {
			map.erase(it);
		}
		return;
	}
	if (it == map.end()) {
		// new price level
		map.try_emplace(price, price, volume);
	} else {
		// existing price level
		it->second.volume = volume;
	}
}

std::pair<double, double> OrderBook::getTopLevel(Side side) const {
	std::lock_guard lock(mtx);
	if (side == Side::BUY) {
		auto it = buyOrders.rbegin();
		return std::make_pair(it->first, it->second.volume);
	} else {
		auto it = sellOrders.begin();
		return std::make_pair(it->first, it->second.volume);
	}
}

std::pair<std::vector<std::pair<double, double>>, double> OrderBook::getTopKLevels(size_t k, Side side) const {
	const pricesMap& map = (side == Side::BUY) ? buyOrders : sellOrders;
	std::vector<std::pair<double, double>> result;
	double volume = 0;
	std::lock_guard lock(mtx);
	k = std::min(k, map.size());
	result.reserve(k);
	if (side == Side::BUY) {
		auto it = map.rbegin();
		while (k--) {
			result.emplace_back(it->first, it->second.volume);
			volume += it->second.volume;
			it++;
		}
	} else {
		auto it = map.begin();
		while (k--) {
			result.emplace_back(it->first, it->second.volume);
			volume += it->second.volume;
			it++;
		}
	}
	return std::make_pair(result, volume);
}

double OrderBook::getVolumeAtPrice(double price, Side side) const {
	const pricesMap& map = (side == Side::BUY) ? buyOrders : sellOrders;
	std::lock_guard lock(mtx);
	auto it = map.find(price);
	if (it == map.end()) {
		throw std::invalid_argument(std::format("No orders at price {}", price));
	}
	return it->second.volume;
}

void OrderBook::notifyUpdate(const std::chrono::steady_clock::time_point& updateTime) {
	lastUpdateTime.store(updateTime, std::memory_order_relaxed);
	updated.store(true, std::memory_order_release);
	updated.notify_one();
}

void OrderBook::clear() {
	std::lock_guard lock(mtx);
	buyOrders.clear();
	sellOrders.clear();
}
