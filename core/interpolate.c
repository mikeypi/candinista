/*
 * Copyright (c) 2024, Joseph Hollinger
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 this
 * list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.

 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "candinista.h"
#include <linux/can.h>
#include <math.h>

bool interpolation_validate(const double *x,
                                   size_t count) {
    if (!x || count < 2)
        return false;

    bool ascending = x[1] > x[0];

    for (size_t i = 1; i < count; i++) {
        if (ascending) {
            if (!(x[i] > x[i - 1]))
                return false;
        } else {
            if (!(x[i] < x[i - 1]))
                return false;
        }
    }

    return true;
}


/*
 * In general, sensor specification provide reading/value pairs so that the
 * values are in ascending order. This routine allows the sensor_descriptor
 * definitions to be in ascending or descending orders.
 */
void interpolation_array_sort(double *x_values, double *y_values,
                              int number_of_interpolation_points) {

  if (number_of_interpolation_points < 2) {
    return;
  }

  if (x_values[0] < x_values[1]) {
    return;
  }

  int i = 0;
  int j = number_of_interpolation_points - 1;

  while (i < j) {
    double Temp = x_values[i];
    x_values[i] = x_values[j];
    x_values[j] = Temp;

    Temp = y_values[i];
    y_values[i++] = y_values[j];
    y_values[j--] = Temp;
  }
}

/*
 * This is harder than it looks. It's possible that the value being interpolated
 * is either equal to an end point of the range or lies entirely outside of the
 * range. A common way to handle that is make up additional data points beyond
 * the range, but that really doesn't solve the issue for points even further
 * outside of the range. For that reason, and because of the way that gauges
 * traditionally work, its better to return the values associated with end
 * points for all points at or beyond the range. This function assumes that the
 * range values are sorted in increasing order.
 */

double linear_interpolate(double knownx, const double *x_values,
                          const double *y_values, int n) {
  if (n < 2 || isnan(knownx))
    return NAN;

  if (knownx <= x_values[0])
    return y_values[0];

  if (knownx >= x_values[n - 1])
    return y_values[n - 1];

  for (int i = 0; i < n - 1; i++) {
    if (knownx <= x_values[i + 1]) {
      double mu = (knownx - x_values[i]) / (x_values[i + 1] - x_values[i]);

      return y_values[i] * (1.0 - mu) + y_values[i + 1] * mu;
    }
  }

  return NAN;
}
