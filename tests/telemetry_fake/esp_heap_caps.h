#pragma once
#include <cstddef>
constexpr auto MALLOC_CAP_INTERNAL=1,MALLOC_CAP_8BIT=2;
struct multi_heap_info_t {std::size_t total_free_bytes{},minimum_free_bytes{};};
std::size_t heap_caps_get_free_size(unsigned); std::size_t heap_caps_get_largest_free_block(unsigned);
std::size_t heap_caps_get_total_size(unsigned); void heap_caps_get_info(multi_heap_info_t*,unsigned);
