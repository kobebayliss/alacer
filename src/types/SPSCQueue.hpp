#pragma once
#include <atomic>
#include <cstdint>
#include <new>
#include <optional>
#include <bit>
#include <memory>

const uint64_t CAPACITY = 4096;

// custom torus queue from https://github.com/kobebayliss/torus
template<typename T, uint64_t capacity>
class SPSCQueue {
	static_assert(std::is_trivially_copyable_v<T>, "SPSCQueue requires trivially copyable object");
	T* buffer;  // align to 64 byte segments for cache friendliness
	static constexpr uint64_t roundedCapacity = std::bit_ceil(capacity);  // round to power of two for one cycle position calculation

	alignas(std::hardware_destructive_interference_size) std::atomic<uint64_t> head = 0;
	alignas(std::hardware_destructive_interference_size) std::atomic<uint64_t> tail = 0;

public:
	uint64_t tailCached = 0;
	uint64_t headCached = 0;
	SPSCQueue() {
		buffer = static_cast<T*>(std::aligned_alloc(64, roundedCapacity * sizeof(T)));
		if (!buffer) throw std::bad_alloc();
	}
	~SPSCQueue () { std::free(buffer); }
	SPSCQueue (const SPSCQueue& other) = delete;
	SPSCQueue& operator=(const SPSCQueue& other) = delete;
	SPSCQueue (SPSCQueue&& other) = delete;
	SPSCQueue& operator=(SPSCQueue&& other) = delete;

	[[nodiscard]] bool tryPush(const T& item) noexcept {
		uint64_t h = head.load(std::memory_order_relaxed);
		if (h - tailCached == roundedCapacity) {
			tailCached = tail.load(std::memory_order_acquire);
			if (h - tailCached == roundedCapacity) return false;
		}
		buffer[h & (roundedCapacity - 1)] = item;
		head.store(h + 1, std::memory_order_release);
		return true;
	}
	[[nodiscard]] std::optional<T> tryPop() noexcept {
		uint64_t t = tail.load(std::memory_order_relaxed);
		if (t == headCached) {
			headCached = head.load(std::memory_order_acquire);
			if (t == headCached) {
				return std::nullopt;
			}
		}
		T item = buffer[t & (roundedCapacity - 1)];
		tail.store(t + 1, std::memory_order_release);
		return item;
	}
	[[nodiscard]] T* claim() noexcept {
		uint64_t h = head.load(std::memory_order_relaxed);
		if (h - tailCached == roundedCapacity) {
			tailCached = tail.load(std::memory_order_acquire);
			if (h - tailCached == roundedCapacity) return nullptr;
		}
		return &buffer[h & (roundedCapacity - 1)];
	}
	void publish() noexcept {
		head.store(head.load(std::memory_order_relaxed) + 1, std::memory_order_release);
	}
	[[nodiscard]] T* front() noexcept {
		uint64_t t = tail.load(std::memory_order_relaxed);
		if (t == headCached) {
			headCached = head.load(std::memory_order_acquire);
			if (t == headCached) {
				return nullptr;
			}
		}
		return &buffer[t & (roundedCapacity - 1)];
	}
	void pop() noexcept {
		tail.store(tail.load(std::memory_order_relaxed) + 1, std::memory_order_release);
	}
};
