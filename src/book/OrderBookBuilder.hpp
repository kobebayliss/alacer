#pragma once
#include <cstdint>
#include <rapidjson/document.h>
#include "OrderBook.hpp"

void addToOrderbook(OrderBook& ob, const rapidjson::Value& orders, Side side);
uint64_t buildInitialOrderbook(OrderBook& ob, std::string& data);
uint64_t buildInitialOrderbook(OrderBook& ob);
