# Cloud Database Demo

This example uses the normal Arclet SDK, not a firmware diagnostic. It runs the
same sequence in Studio Local and in a real Development build and stops at the
first unexpected status, showing the step and the code.

| Button | Sequence | Expected |
| --- | --- | --- |
| **A**, private | create, read, update, write with the old revision, read, delete, read | 204, 200, 204, 409, 200, 204, 404 |
| **B**, shared | read, write with the current revision, read again | 200, 403, 200 |

**Private OK** and **Shared OK** mean that every status, revision and byte matched.
Each private run picks a new key and removes it at the end, so a run can be
repeated. While a run is active, **B** cancels it. A write already accepted by the
server can still be committed, and a cancelled run can leave its record behind.
A conflict is never retried automatically.

Set your real project ID in game.json. In Services, explicitly grant Database
for the test build and create two disposable collections with schema version 1:

- `diagnostics`, per player: the owner may read, create, update and delete.
- `notice`, shared: signed-in players may read, only the server may write. Add
  one record with the key `news`.

Share the signed version in Testers, then launch it using a linked Arclet ID.
Run **A** as one player and **B** as another. Testers documents are separate from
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
