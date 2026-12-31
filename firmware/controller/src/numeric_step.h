// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#pragma once
// Speed is measured by the encoder, not by how many events the UI batches.
// Use unaccelerated clicks so the speed boost is applied exactly once.
inline float numericStep(int rate, bool precision) {
  if (precision) {
    return rate > 40 ? 1.0f : rate > 20 ? 0.01f : rate > 10 ? 0.0001f : 0.00001f;
  }
  return rate > 40 ? 10.0f : rate > 20 ? 1.0f : rate > 10 ? 0.5f : 0.1f;
}
