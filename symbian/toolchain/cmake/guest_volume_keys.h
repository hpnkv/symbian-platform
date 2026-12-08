// SPDX-License-Identifier: Apache-2.0

#ifndef SYMBIAN_GUEST_VOLUME_KEYS_H_
#define SYMBIAN_GUEST_VOLUME_KEYS_H_

#include <absl/base/nullability.h>

class CBase;

namespace symbian {

using VolumeKeyCallback = void(void* absl_nullable, int);

// Run on a thread with a native active scheduler. This function can leave.
// The callback receives +1 or -1 for a press or click. Delete the returned
// listener on the opening thread before stopping the scheduler.
CBase* absl_nonnull OpenVolumeKeysL(VolumeKeyCallback* absl_nonnull callback,
                                    void* absl_nullable context);

}  // namespace symbian

#endif
