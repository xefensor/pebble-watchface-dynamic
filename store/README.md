# Dynamic Store release handoff

The 1.0.5 PBW updates the existing Dynamic listing. It retains the UUID,
both Time 2 and Round 2, the plugin and the existing permission scope.
The existing public version is 1.0.4; no 1.0.5 draft or release was uploaded.

`upload-map.json` lists the PBW checksum, text and exact screenshot order.
Each platform has five native, unframed screenshots and an updated 720×320
XOCE banner with an unaltered native capture. The old artwork remains
available as historical source; the visual elements and attribution carry
forward. The editor's separate stage previews are audited for both platforms.

In the Developer Dashboard, open the existing Dynamic listing and choose
**New Release**. Select the checked PBW and enter `release-notes.txt`.
Leave **Publish immediately** unchecked to create a draft. Apply the
description and platform images from the map only when ready to update
the public listing, since saving listing edits changes the live page.

Use the version in the map, never reuse the published 1.0.4 number. Check
for a private draft first. A physical Time 2 paired with the current
Pebble phone app is recommended for the final upgrade and motion smoke
test; emulator results do not establish device frame time or battery life.

[Pebble submission requirements](https://developer.repebble.com/guides/appstore-publishing/preparing-a-submission/)
· [Dashboard release steps](https://developer.repebble.com/guides/appstore-publishing/publishing-an-app/)
