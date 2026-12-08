#include <exception>
#include <string_view>

#include "probe.h"

int main() {
  int destroyed = 0;
  try {
    ThrowWithGuard(&destroyed);
  } catch (const ProbeError& error) {
    if (error.code != 7 || destroyed != 1) {
      return -151;
    }
  } catch (...) {
    return -152;
  }

  try {
    ThrowRuntimeError();
  } catch (const std::exception& error) {
    return std::string_view(error.what()) == "guest runtime exception" ? 0
                                                                     : -153;
  } catch (...) {
    return -154;
  }
}
