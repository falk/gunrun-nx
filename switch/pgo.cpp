// Training builds only. Stream GCC's counters over nxlink before socketExit.
// Intercept registration so libgcov never tries to open files on the console.
#include <cstdio>
#include <cstdlib>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
extern "C" {
#include <gcov.h>
}

namespace {
const gcov_info* units[64];
unsigned count;

struct Output {
  char line[1025];
  unsigned used = 0;
  unsigned bytes = 0;

  void flush() {
    if (used) std::printf("[PGO] %.*s\n", static_cast<int>(used), line);
    used = 0;
  }
};

void filename(const char* name, void*) {
  std::printf("[PGO] file %s\n", name);
}

void data(const void* bytes, unsigned size, void* context) {
  constexpr char digits[] = "0123456789abcdef";
  auto& out = *static_cast<Output*>(context);
  out.bytes += size;
  auto p = static_cast<const unsigned char*>(bytes);
  for (unsigned i = 0; i < size; ++i) {
    out.line[out.used++] = digits[p[i] >> 4];
    out.line[out.used++] = digits[p[i] & 15];
    if (out.used == sizeof(out.line) - 1) out.flush();
  }
}
} // namespace

extern "C" void __wrap___gcov_init(gcov_info* info) {
  if (count < sizeof(units) / sizeof(*units)) units[count] = info;
  ++count;
}

extern "C" void __wrap___gcov_exit() {}

void dump_profiles(int socket) {
  if (count == 0 || count > sizeof(units) / sizeof(*units)) {
    std::printf("[PGO] invalid unit count %u\n", count);
    return;
  }
  Output out;
  for (unsigned i = 0; i < count; ++i) {
    __gcov_info_to_gcda(units[i], filename, data, [](unsigned n, void*) { return std::malloc(n); }, &out);
    out.flush();
    std::printf("[PGO] end %u\n", out.bytes);
    out.bytes = 0;
  }
  std::printf("[PGO] done %u\n", count);
  std::fflush(stdout);
  // socketExit can discard queued bytes. Send EOF and give nxlink time
  // to acknowledge the last profile and close its side of the connection.
  if (shutdown(socket, SHUT_WR) == 0) {
    pollfd peer{socket, POLLIN, 0};
    poll(&peer, 1, 5000);
  }
  close(socket);
}
