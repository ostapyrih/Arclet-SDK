# Cloud Files Demo

In Developer Console → Services → Cloud Storage, enable game access in the
chosen environment (Development, Testers or Store) and create a private
`diagnostics` collection. Allow `isOwner` on create, read and update and
allow `text/plain` with a limit of at least 512 bytes. Upload the exact
signed build. Press A to write and compare the file byte for byte. Repeat
to verify revision checks work for an existing file. B cancels locally.
The first native profile supports files up to 4096 bytes.
