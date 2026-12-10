// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#include <sys/stat.h>

#include <string>

#include <absl/base/nullability.h>

extern "C" {
#include "SDL_internal.h"
#include "filesystem/SDL_sysfilesystem.h"
}

#include "app_config.h"
#include "symbian_guest_services.h"

namespace {

char* absl_nullable Duplicate(const std::string& path) {
  return SDL_strdup(path.c_str());
}

}  // namespace

// The app's resource folder on the executable's drive, such as "E:/game/".
// Without a configured folder, resources live in the private folder.
extern "C" char* absl_nullable SDL_SYS_GetBasePath(void) {
  const std::string private_path = symbian::PrivateDataPath();
  const char* absl_nullable folder = SymbianSdlResourceFolder();
  if (folder == nullptr || folder[0] == '\0') {
    return Duplicate(private_path);
  }
  std::string path = private_path.substr(0, 2);
  if (folder[0] != '/') {
    path += '/';
  }
  path += folder;
  if (path.back() != '/') {
    path += '/';
  }
  return Duplicate(path);
}

// Platform security already isolates the private folder by secure ID, so the
// organization and application names do not add another level.
extern "C" char* absl_nullable SDL_SYS_GetPrefPath(const char* absl_nullable,
                                                   const char* absl_nullable) {
  const std::string path = symbian::PrivateDataPath();
  ::mkdir(path.c_str(), 0700);
  return Duplicate(path);
}

extern "C" char* absl_nullable SDL_SYS_GetUserFolder(SDL_Folder) {
  SDL_Unsupported();
  return nullptr;
}
