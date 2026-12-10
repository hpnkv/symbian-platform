// SPDX-License-Identifier: Apache-2.0

#include <cstdio>

#include "symbian_guest_services.h"

// Keep the frozen placement-new declarations out of libc++.
#include <e32std.h>

#include "native_cpp_compat.h"

namespace symbian {

std::string PrivateDataPath() {
  const RProcess process;
  const TFileName filename = process.FileName();
  char drive = 'C';
  if (filename.Length() >= 2 && filename[1] == ':') {
    const TUint16 first = filename[0];
    if (first >= 'A' && first <= 'Z') {
      drive = static_cast<char>(first);
    } else if (first >= 'a' && first <= 'z') {
      drive = static_cast<char>(first - 'a' + 'A');
    }
  }
  char path[21];
  std::snprintf(path, sizeof(path), "%c:/private/%08x/", drive,
                static_cast<unsigned>(process.SecureId().iId));
  return path;
}

}  // namespace symbian
