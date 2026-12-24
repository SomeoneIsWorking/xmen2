#include "gpu_matrix.h"

#include <string.h>

namespace x2::gpu {

void gpu_matrix_multiply(const float a[16], const float b[16], float out[16]) {
  /* A row of the product is b's rows, each times its element of a's row. */
  typedef float Row __attribute__((vector_size(16)));
  Row of_b[4], result[4];
  memcpy(of_b, b, sizeof of_b);
  for (int row = 0; row < 4; row++) {
    Row value = {};
    for (int k = 0; k < 4; k++)
      value += a[row * 4 + k] * of_b[k];
    result[row] = value;
  }
  memcpy(out, result, sizeof result);
}

} // namespace x2::gpu
