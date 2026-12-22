# Server Demo

The server code of a game saves a player's best round and the game's record in Cloud
Database. In the Developer Console, enable Database for the environment and create two
collections: `progress` (each player's own) and `records` (shared). Give both the rules
`{"version": 1, "read": "signedIn"}`: players read, only the server writes.
