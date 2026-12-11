#include <boost/json/src.hpp>

#include <cstddef>
#include <cstring>

extern "C" size_t __cdecl __std_find_first_not_of_trivial_pos_1(
    const void* haystack, size_t haystack_len,
    const void* needle, size_t needle_len) noexcept {
    const auto* h = static_cast<const unsigned char*>(haystack);
    const auto* n = static_cast<const unsigned char*>(needle);
    for (size_t i = 0; i < haystack_len; ++i) {
        if (std::memchr(n, h[i], needle_len) == nullptr) {
            return i;
        }
    }
    return haystack_len;
}
