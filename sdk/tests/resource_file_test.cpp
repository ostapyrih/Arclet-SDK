// arc_resource_* over a fake resource table.
#undef NDEBUG
#include "fake_sys.h"
#include <arclet/resource_file.h>
#include <assert.h>
#include <string.h>

const ArcSys *arc_sys;
static const char kData[] = "0123456789";

int main() {
  FakeSys fake;
  arc_sys = &fake.sys;
  fake.resources.size = [] { return 10u; };
  fake.resources.read = [](uint32_t at, void *buf, uint32_t n) -> int32_t {
    assert(at + n <= 10);
    memcpy(buf, kData + at, n);
    return int32_t(n);
  };
  ArcResourceFile f;
  char b[16] = {};
  assert(!arc_resource_open(&f, 0, 0) && arc_resource_read(&f, b, 16) == 10 && !memcmp(b, kData, 10));
  assert(arc_resource_read(&f, b, 1) == 0 && arc_resource_tell(&f) == 10);
  assert(!arc_resource_open(&f, 2, 4) && arc_resource_seek(&f, -1, ARC_RESOURCE_END) == 3);
  assert(arc_resource_read(&f, b, 9) == 1 && b[0] == '5');
  assert(arc_resource_seek(&f, 5, ARC_RESOURCE_SET) == -1 && arc_resource_seek(&f, -5, ARC_RESOURCE_CUR) == -1);
  assert(arc_resource_tell(&f) == 4 && arc_resource_seek(&f, -4, ARC_RESOURCE_CUR) == 0);
  assert(arc_resource_open(&f, 10, 0) == -1 && arc_resource_open(&f, 4, 7) == -1);
}
