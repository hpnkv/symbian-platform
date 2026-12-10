#include <charconv>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <system_error>

namespace fs = std::filesystem;

int main() {
  const fs::path drive = "E:/";
  const fs::path path = "E:\\private\\e00050b2\\old\\..\\save.dat";
  if (!path.is_absolute() || path.root_name() != "E:" ||
      path.lexically_normal() != "E:/private/e00050b2/save.dat" ||
      !path.lexically_relative("C:/").empty() ||
      (drive / "C:/file") != "C:/file" || (drive / "\\folder") != "E:/folder" ||
      fs::path("E:relative").is_absolute()) {
    return -101;
  }

  std::error_code error;
  if (!fs::current_path(error).is_absolute() || error ||
      !fs::absolute("relative", error).is_absolute() || error) {
    return -102;
  }

  const fs::path root = drive / "private/e00050b2";
  const fs::path directory = root / "filesystem-probe";
  const fs::path nested = directory / "nested";
  const fs::path file = nested / "save.dat";
  if (!fs::exists(directory, error) &&
      (fs::create_directory(nested, error) ||
       error != std::errc::no_such_file_or_directory)) {
    return -109;
  }
  fs::create_directories(nested, error);
  if (error || !fs::is_directory(nested, error) || error ||
      fs::create_directories(nested, error) || error) {
    return -103;
  }

  std::ofstream output(file, std::ios::binary);
  output.write("data", 4);
  output.close();
  if (!output) {
    return -104;
  }
  std::fstream update(file, std::ios::binary | std::ios::in | std::ios::out);
  update.seekp(3);
  update.put('e');
  update.close();
  std::ofstream append(file, std::ios::binary | std::ios::app);
  append.put('!');
  append.close();
  if (!update || !append) {
    return -105;
  }
  std::ifstream input(file, std::ios::binary | std::ios::ate);
  if (!input || input.tellg() != 5) {
    return -110;
  }
  char buffer[5];
  input.seekg(0);
  input.read(buffer, sizeof(buffer));
  if (!input || input.gcount() != 5 || std::string_view(buffer, 5) != "date!" ||
      input.get() != std::char_traits<char>::eof() || !input.eof()) {
    return -111;
  }
  input.close();
  std::ifstream missing(nested / "missing");
  if (missing) {
    return -112;
  }
  char number[16];
  const auto formatted = std::to_chars(number, number + sizeof(number), 0.1);
  if (formatted.ec != std::errc{} ||
      std::string_view(number, formatted.ptr) != "0.1") {
    return -113;
  }
  if (std::to_chars(number, number + 1, 0.1).ec != std::errc::value_too_large) {
    return -114;
  }
  if (!fs::is_regular_file(file, error) || error ||
      fs::file_size(file, error) != 5 || error ||
      fs::last_write_time(file, error) == fs::file_time_type::min() || error ||
      fs::exists(nested / "missing", error) || error) {
    return -106;
  }

  fs::directory_iterator entry(nested, error);
  const fs::directory_iterator end;
  if (error || entry == end || entry->path().filename() != "save.dat" ||
      !entry->is_regular_file(error) || error ||
      entry.increment(error) != end || error) {
    return -107;
  }

  if (!fs::remove(file, error) || error || fs::remove(file, error) || error ||
      !fs::remove(nested, error) || error || !fs::remove(directory, error) ||
      error) {
    return -108;
  }
  return 0;
}
