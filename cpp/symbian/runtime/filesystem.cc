#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <system_error>

#include <absl/base/nullability.h>
#include <sys/stat.h>
#include <unistd.h>

#include "error.h"

_LIBCPP_BEGIN_NAMESPACE_FILESYSTEM
_LIBCPP_BEGIN_EXPLICIT_ABI_ANNOTATIONS

namespace detail {
template <>
inline file_status error_value<file_status>() {
  return file_status(file_type::none);
}
}  // namespace detail

namespace {

bool Missing(const error_code& error) {
  return error == errc::no_such_file_or_directory ||
         error == errc::not_a_directory;
}

int ReadStat(const path& p, struct stat* absl_nonnull info, bool follow) {
  return follow ? ::stat(p.c_str(), info) : ::lstat(p.c_str(), info);
}

file_type FileType(mode_t mode) {
  switch (mode & S_IFMT) {
    case S_IFREG:
      return file_type::regular;
    case S_IFDIR:
      return file_type::directory;
    case S_IFLNK:
      return file_type::symlink;
    case S_IFBLK:
      return file_type::block;
    case S_IFCHR:
      return file_type::character;
    case S_IFIFO:
      return file_type::fifo;
    case S_IFSOCK:
      return file_type::socket;
    default:
      return file_type::unknown;
  }
}

file_status ReadStatus(const path& p, error_code* absl_nullable ec,
                       bool follow) {
  detail::ErrorHandler<file_status> error(follow ? "status" : "symlink_status",
                                          ec, &p);
  struct stat info{};
  if (ReadStat(p, &info, follow) == 0) {
    return file_status(FileType(info.st_mode),
                       static_cast<perms>(info.st_mode & 07777));
  }
  const auto code = detail::capture_errno();
  if (Missing(code)) {
    if (ec) {
      *ec = code;
    }
    return file_status(file_type::not_found);
  }
  return error.report(code);
}

}  // namespace

path __current_path(error_code* absl_nullable ec) {
  detail::ErrorHandler<path> error("current_path", ec);
  // The native limit is measured in UTF-16 code units. Allow up to four
  // UTF-8 bytes per unit plus the terminating NUL.
  std::array<char, 1025> buffer;
  if (!::getcwd(buffer.data(), buffer.size())) {
    return error.report(detail::capture_errno());
  }
  return path(buffer.data()).make_preferred();
}

void __current_path(const path& p, error_code* absl_nullable ec) {
  detail::ErrorHandler<void> error("current_path", ec, &p);
  if (::chdir(p.c_str()) != 0) {
    error.report(detail::capture_errno());
  }
}

path __absolute(const path& p, error_code* absl_nullable ec) {
  detail::ErrorHandler<path> error("absolute", ec, &p);
  if (p.is_absolute()) {
    return p;
  }

  error_code cwd_error;
  const path cwd = __current_path(&cwd_error);
  if (cwd_error) {
    return error.report(cwd_error);
  }
  if (p.has_root_name() && p.root_name() != cwd.root_name()) {
    // Open C exposes only the process working directory, so there is no
    // independent working directory to use for another drive's relative path.
    return error.report(errc::invalid_argument);
  }
  return cwd / p;
}

file_status __status(const path& p, error_code* absl_nullable ec) {
  return ReadStatus(p, ec, true);
}

file_status __symlink_status(const path& p, error_code* absl_nullable ec) {
  return ReadStatus(p, ec, false);
}

bool __create_directory(const path& p, error_code* absl_nullable ec) {
  detail::ErrorHandler<bool> error("create_directory", ec, &p);
  if (p.empty()) {
    return error.report(errc::invalid_argument);
  }
  const auto parent = p.parent_path();
  if (!parent.empty() && parent != p) {
    error_code parent_error;
    if (!is_directory(__status(parent, &parent_error))) {
      return error.report(
          parent_error ? parent_error : make_error_code(errc::not_a_directory));
    }
  }
  auto name = p.native();
  // Open C ultimately passes a Symbian directory descriptor to
  // RFs::MkDir. A trailing separator marks the last component as a directory.
  if (name.back() != '/' && name.back() != '\\') {
    name += '/';
  }
  if (::mkdir(name.c_str(), 0777) == 0) {
    return true;
  }
  const auto code = detail::capture_errno();
  if (code == errc::file_exists) {
    error_code status_error;
    const auto status = __status(p, &status_error);
    if (is_directory(status)) {
      return false;
    }
  }
  return error.report(code);
}

bool __create_directories(const path& p, error_code* absl_nullable ec) {
  detail::ErrorHandler<bool> error("create_directories", ec, &p);
  if (p.empty()) {
    return error.report(errc::invalid_argument);
  }
  error_code status_error;
  const auto status = __status(p, &status_error);
  if (is_directory(status)) {
    return false;
  }
  if (!Missing(status_error)) {
    return error.report(status_error ? status_error
                                     : make_error_code(errc::file_exists));
  }

  const path parent = p.parent_path();
  // Create the parents first. Open C does not consistently report missing
  // parents through mkdir's errno on EKA2.
  error_code create_error;
  if (!parent.empty() && parent != p) {
    __create_directories(parent, &create_error);
    if (create_error) {
      return error.report(create_error);
    }
  }
  const bool child_created = __create_directory(p, &create_error);
  return create_error ? error.report(create_error) : child_created;
}

bool __remove(const path& p, error_code* absl_nullable ec) {
  detail::ErrorHandler<bool> error("remove", ec, &p);
  error_code status_error;
  const auto status = __symlink_status(p, &status_error);
  if (Missing(status_error)) {
    return false;
  }
  if (status_error) {
    return error.report(status_error);
  }
  if ((is_directory(status) ? ::rmdir(p.c_str()) : ::unlink(p.c_str())) == 0) {
    return true;
  }
  const auto code = detail::capture_errno();
  return Missing(code) ? false : error.report(code);
}

file_time_type __last_write_time(const path& p, error_code* absl_nullable ec) {
  detail::ErrorHandler<file_time_type> error("last_write_time", ec, &p);
  struct stat info{};
  if (::stat(p.c_str(), &info) != 0) {
    return error.report(detail::capture_errno());
  }
  return file_time_type(chrono::seconds(info.st_mtime));
}

uintmax_t __file_size(const path& p, error_code* absl_nullable ec) {
  detail::ErrorHandler<uintmax_t> error("file_size", ec, &p);
  struct stat info{};
  if (::stat(p.c_str(), &info) != 0) {
    return error.report(detail::capture_errno());
  }
  if (!S_ISREG(info.st_mode)) {
    return error.report(S_ISDIR(info.st_mode) ? errc::is_a_directory
                                              : errc::not_supported);
  }
  return info.st_size;
}

uintmax_t __hard_link_count(const path& p, error_code* absl_nullable ec) {
  detail::ErrorHandler<uintmax_t> error("hard_link_count", ec, &p);
  struct stat info{};
  if (::stat(p.c_str(), &info) != 0) {
    return error.report(detail::capture_errno());
  }
  return info.st_nlink;
}

error_code directory_entry::__do_refresh() noexcept {
  // Keep metadata queries on the same status path as directory enumeration.
  __data_.__reset();
  error_code ec;
  __symlink_status(__p_, &ec);
  return ec;
}

_LIBCPP_END_EXPLICIT_ABI_ANNOTATIONS
_LIBCPP_END_NAMESPACE_FILESYSTEM
