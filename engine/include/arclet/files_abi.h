#pragma once
#include <arclet/database_abi.h>

/* Cloud Files through ArcFilesApi: the same request shape as the Database.
   Legacy requests use reserved=0. Extended GET sets reserved=1. Extended PUT
   sets reserved=1+(size>>16). On GET success the high 16 bits of the returned
   byte count are in result.reserved. The ABI layout and Database are unchanged. */
enum { ARC_FILES_MAX_BYTES = 8 * 1024 * 1024 };
typedef ArcDatabaseRequest ArcFilesRequest;
typedef ArcDatabaseResult ArcFilesResult;
