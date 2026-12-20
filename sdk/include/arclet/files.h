#pragma once
#include <arclet/cloud_client.h>
#include <arclet/files_abi.h>

#define ARC_FILES_STREAMING 1

namespace arc {
// Arclet Cloud Files: bytes of up to ARC_FILES_MAX_BYTES per file. Needs the "cloud-files"
// feature, which lists the files interface and its permission.
struct FileResult {
  uint64_t revision;
  uint32_t schema, length, reserved;
};
class Files : public detail::CloudClient<Files, &ArcSys::files, ARC_FILES_MAX_BYTES, 1, FileResult> {
 public:
  static void mark() { ARCLET_MARK_USE(cloud_files); }
  // Feed exactly length bytes in order, then poll. Each write copies the
  // supplied bytes before returning. Cancel to abandon a partial upload.
  int32_t beginPut(const char *collection, const char *key, uint32_t schema, uint64_t revision, size_t length) {
    return begin(ARC_DATABASE_PUT, collection, key, schema, revision, nullptr, length, true);
  }
  int32_t write(const void *bytes, size_t length) { return append(bytes, length); }
  // Revision 0 creates a file; otherwise use the exact positive revision returned
  // by a prior read/write. On 409 the caller resolves and explicitly tries again.
  int32_t put(const char *collection, const char *key, uint32_t schema, uint64_t revision, const void *bytes,
              size_t length) {
    return begin(ARC_DATABASE_PUT, collection, key, schema, revision, bytes, length);
  }
};
}  // namespace arc
