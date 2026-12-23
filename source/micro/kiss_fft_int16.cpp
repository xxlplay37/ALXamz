#include <cstdint>

#include "kiss_fft_common.h"

#define FIXED_POINT 16
namespace kissfft_fixed16 {
#include "kiss_fft.cc"
#include "kiss_fftr.cc"
}  // namespace kissfft_fixed16
#undef FIXED_POINT
