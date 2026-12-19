#pragma once
#include <arclet/cloud_client.h>

namespace arc {
// Arclet Cloud Database: JSON rows of up to ARC_DATABASE_MAX_JSON bytes. Needs the
// "cloud-database" feature, which lists the database interface and its permission.
class Database : public detail::CloudClient<Database, &ArcSys::database, ARC_DATABASE_MAX_JSON, 2> {
 public:
  static void mark() { ARCLET_MARK_USE(cloud_database); }
  // Revision 0 creates a row; otherwise use the exact positive revision returned
  // by a prior read/write. On 409 the caller resolves and explicitly tries again.
  int32_t put(const char *collection, const char *key, uint32_t schema, uint64_t revision, const char *json,
              size_t length) {
    return begin(ARC_DATABASE_PUT, collection, key, schema, revision, json, length);
  }
};
}  // namespace arc
