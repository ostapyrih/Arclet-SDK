#pragma once
#include <arclet/database_abi.h>

// Separate Files operations, using the same fixed ArcLocal message shape.
// This first native profile keeps at most one 4 KiB payload in the OS.
enum { ARC_CLOUD_FILES_BEGIN = 17, ARC_CLOUD_FILES_WRITE,
       ARC_CLOUD_FILES_POLL, ARC_CLOUD_FILES_READ, ARC_CLOUD_FILES_CANCEL };
enum { ARC_FILES_MAX_BYTES = 4096 };
typedef ArcDatabaseRequest ArcFilesRequest;
typedef ArcDatabaseResult ArcFilesResult;
// ArcCaps::flags bit (additive, no SystemApi layout change).
enum { ARC_CAP_CLOUD_FILES = 1 << 14 };

// Signed manifest capability; independent from Cloud Database.
#define ARC_FEAT_CLOUD_FILES (1u << 10)
