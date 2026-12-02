#pragma once
#include <cstdint>
#include "OrderBook.hpp"

uint64_t buildInitialOrderbook(OrderBook& ob, std::string& data);
uint64_t buildInitialOrderbook(OrderBook& ob);
