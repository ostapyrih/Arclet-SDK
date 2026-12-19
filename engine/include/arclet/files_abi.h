#pragma once
#include <arclet/database_abi.h>

/* Cloud Files through ArcFilesApi: the same request shape as the Database.
   This native profile keeps at most one 4 KiB file in the OS. */
enum { ARC_FILES_MAX_BYTES = 4096 };
typedef ArcDatabaseRequest ArcFilesRequest;
typedef ArcDatabaseResult ArcFilesResult;
