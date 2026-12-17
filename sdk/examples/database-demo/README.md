# Cloud Database Demo

This example uses the normal Arclet SDK, not a firmware diagnostic. It displays the
real result on the console. Press **A** to read an existing revision, compare-and-set
a JSON object larger than one console packet, then read the exact bytes and
verify the result on screen. **B** cancels the caller's request; a write already
accepted by the server can still be committed. A conflict is visible and never
retried automatically.

Set your real project ID in game.json. In Services, explicitly grant Database
for the test build and create a disposable per-player `diagnostics` collection
and allow the game to read and write it. Share the signed version in Testers,
then launch it using a linked Arclet ID. Testers documents are separate from
the Store version on the same Arclet Network. No cloud save backup is involved.
This development sample targets the new SDK/firmware surface, not stock OS 0.1.42.
A desktop simulator without authorized runtime transport correctly shows
**Cloud Data unavailable** and never writes to the live service.

## Game API

Include `<arclet/database.h>`, declare the feature **cloud-database** in
`game.json`, and keep one `arc::Database` instance during a game. The OS holds
one pending request, does network I/O off the render thread, and never gives the
game any Arclet ID credentials, raw endpoint, or cross-project selectors.

- `get(collection, key)`: schedule a read. Game reads results into caller-owned
  buffers, chunk by chunk, after `poll()` returns 200. No terminal success
  indication before the response is ready.
- `put(collection, key, schema, revision, json, byteCount)`: send a JSON object,
  up to 4096 bytes. Revision **0** creates; updates need the exact prior
  revision. The OS copies request bytes before the call returns. JSON storage can normalize whitespace and key order; compare objects semantically unless you deliberately use canonical text as in the demo.
- `erase(collection, key, schema, revision)`: remove one record using exact revision.
- `poll()`: 0 pending; HTTP status (200 read, 204 mutation, 404 missing, 409 conflict,
  429 quota/busy) or a negative local error. Reads and puts report schema/revision; delete has no resulting row metadata. Consume a read result or cancel before the next request.
- `cancel()`: stop receiving the result; it is not a distributed rollback.
- Keys and collection names: 1–48 ASCII letters/digits, underscore or hyphen.
  The service validates JSON, grants and quotas. API responses never give a
  developer direct database access or raw SQL.

There is no File Storage client or cloud save API in this example.
