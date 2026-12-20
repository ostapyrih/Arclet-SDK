# Cloud Files Demo

Enable File Storage in the game's selected realm and configure a private
`diagnostics` collection. Allow `isOwner` on create, read and update and
allow `text/plain` with a limit of at least 512 bytes. Upload the exact
signed build. Press A to write and compare the file byte for byte. Repeat
to verify revision checks work for an existing file. B cancels locally.
The demo uses a small in-memory file. For larger transfers up to 8 MiB, use beginPut and write as described in the SDK API guide.
