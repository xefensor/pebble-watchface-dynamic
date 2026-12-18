# Dynamic: current UI

This is the UI contract for the Dynamic development candidate on Time 2 and
Round 2. The [usage guide](USAGE.md) describes phone categories and setup.
Published builds keep the UI and evidence from their own release snapshots.
Historical captures retain their actual versions and renderer-reuse proof; the
[earlier contract](https://github.com/xefensor/pebble-watchface-dynamic/blob/2254f08ac3a574df11ccb23ea6e3337e53bbe3b2/docs/UI.md) remains in its original source snapshot.

Readable Roboto Condensed utility roles and dominant Fredoka values are the accepted main UI. The idle clock keeps its established glyph size. The date leads the clock in Idle and Peek, and moves beside the clock as a compact numeric date during activities. The short active header gives the reading dock and two activities more room. The optional secondary activity sits below the primary value and its own details, using a smaller symbol and keeping an essential value before optional identity. A hidden secondary must not escape through the navigation source. Animated layouts, Peek response and genuine item transitions are part of Dynamic's design. Dynamic has no physical action rail.

Dynamic has an independent Text Size choice: Follow Pebble, Small, Medium or
Large. Follow Pebble reads the system size on launch; manual choices use the same
profiles. They apply to supporting text roles. Medium retains the established
sizes. The default Fredoka clock keeps its original shaping and layout.

| Effective size | Date | Text body | Roboto labels, captions and units | Music artist |
| --- | --- | --- | --- | --- |
| Small | 22 | 22 | 20 | 16 |
| Medium | 26 | 24 | 22 | 20 |
| Large | 28 | 28 | 26 | 22 |

These are Dynamic's face-specific roles. Native watch apps use PebbleOS's native
font table. The independently pinned UI library supplies the common OS-choice
mapping, symbols and aspect-fit image geometry; the face owns font resources,
measurements, state, expiry and layout. Emery's OS Small/Medium/Large correspond
to SDK content-size values 1/2/3, read again after relaunch.

Activity values retain Fredoka's numeric fitting, with corresponding vector-unit
sizes; the main clock is independent of all supporting roles.

The same selected fonts measure and draw text. Secondary row height follows its
actual glyph ink. Primary blocks, footer heights, units and line counts fit the
remaining area. Optional secondary activities yield before required state, value
or units; a long required footer can wrap over three lines. An unfit secondary
remains absent from both native paint and Open Activity navigation. The eight
bundled Roboto sizes now include 28; the unused 11-point resource was removed.
The complete source glyph repertoire and visible missing-glyph fallback remain.

## Complication layout

Columns and Stacked rows present the selected global Pebble reading pair.
**Four when idle** adds the next pair in a compact idle grid. Both expanded
arrangements fold into the selected two columns for activities and Timeline
Peek, giving the primary activity more vertical space. Optional explicit shake switching
can select slots 1–2, 3–4 or 5. The default subscription scope is two; the idle
grid requests four and shake switching requests five. Each reading combines a
source symbol and its value/unit in one group.
The idle value targets 40px; activity and Peek values target 28px. Units and
meaningful captions use the effective secondary Roboto role. Clock/date geometry and the ACT3
activity composition remain independent of this reading layout.

Ordinary temperature and rain captions are omitted when their symbols and units
already identify the reading, including generic “Chance of rain” boilerplate.
Feels-like, high/low, forecast, custom labels and
needed public source names remain. Rain and humidity have different symbols.
The phone adapter passes public source context through the existing label field;
music and notification identity retain their transient privacy boundary.

Fit complete values and units before optional decoration. A long unit can use
the second line when that line is free. Percent stays beside its number,
including `100%`; the paired numeric size reduces within its existing range
when needed to fit the complete percentage and symbol. A meaningful caption keeps its own second line. Numeric overflow uses a clear localized fallback, rather than
silently cutting digits or reducing them to tiny text. Free text starts at its
beginning and can use bounded wrapping/ellipsis. Images preserve aspect ratio.

Complication icons use the active, contrast-aware accent colour. In split mode,
the painted accent is adjusted independently for each surface when needed
for 3:1 contrast, without changing either saved palette. Numbers and units
keep the foreground colour, and provider images retain their source palette.
Complications have no progress underlines. The top rail marks the dock only
when the measured clock and first reading leave room; absent readings have no
rail. The active layout closes the dock with a bottom rail above the primary,
whether one or two activities fit. The line uses the existing clear gutter. When shake switching has more than one configured
page, the cap’s center mark shows the available pages instead: the wider
mark is the selected pair. No mark is added outside the existing reading cap.
The secondary row sits lower with its own short separator, leaving the primary type intact.
The base point of the clock does not change just to place the rail.
Four when idle uses a shallower header to preserve two reading rows. The
activity stage follows measured reading ink, not an empty caption row. A
secondary shelf is anchored below the primary; long primary detail can still
displace it. Round 2 uses the wider chord for the primary footer when a
secondary shelf lifts it away from the bottom. The optional rain line sits
beneath the dock in Idle.
Qualifiers, second-line units and other reading shapes retain their space.
Loading, unavailable and expired states clear the old
value, retaining only permitted identity. Unconfigured positions stay empty; the
other reading does not move into their place.

Clock and reading groups animate between idle and activity layouts with bounded,
monotonic Pebble timing. Native Peek follows the available height rather than
snapping to another layout. Reading groups derive second-line leading from their
actual text metrics and move upward when the unobstructed area requires it.
The date only enters the active side slot once it clears the clock, and both
sets of ink are considered before starting the lower colour palette.
Genuine source/run or media-item replacements retain an incoming transition.
Ordinary ticks and repeated data do not replay it. Expiry/privacy still clear
immediately, and covered views do not schedule decorative work.

These animations are intentional. Improve their timing, paths and clipping;
removing them is a separate user decision, not a substitute for fixing them.

The released app embeds its checked Core **0.6.1-dev.1** snapshot for the
public-label callback and opt-in four/five-slot support. Activities **0.4.5** and
UI **0.1.3** are independently pinned alongside it in `vendor/`. These package
versions do not imply standalone public library releases. The v4 wire, message-key numbering, saved preferences and
global complication picker are unchanged. Forecast-series charts and new native
health sources are separate features, not part of this layout change.

Animation endpoints preserve the large type roles and readable spacing. The
underline removal, accent icons and expanded activity area remain independent
of the motion correction.

Preserve UUID, appended message-key numbering, ACT3 source/run identity, observation and original validity. Private media/notification content is transient. Keep one native render plan, one static secondary row and one shared queue. Text starts at its beginning and truncates; no marquee, activity/text paging or silent rotation. Optional explicit shake paging changes only the selected reading pair. Only genuinely painted original record indices may be confirmed/exported for navigation. Clock ticks never persist state or send messages. Covered views reconcile expiry without decorative work or fresh presentation claims.

<a name="per-face-display-settings"></a>

## Phone categories and per-face display settings

Fonts, Colours, Layout and Activities are direct tabs above the watch
preview. Help & status remains separate. Layout puts readings, clock and
display controls into three clearly named groups. Each tab shares one draft
and Save/Discard bar. The Activities tab remembers its own sample scene,
so returning to the editor restores the previously selected watch preview.
The offline editor embeds fresh native examples for both watch shapes. Preview
scenes still indicate when custom fonts and layouts are approximated. The idle
preview reflects the optional hourly rain strip. Category navigation
preserves edits and focus context.
Activities uses an explicit Reorder/Done mode; the current usage guide shows the
actual controls. Save confirms phone persistence separately from watch application.


The Colours tab shows the saved watch appearance rule. Change offers Always Day,
Always Night and Follow Quiet Time. A pending change stays labelled until the
phone confirms the save. Follow Quiet Time uses Day normally and Night during
Quiet Time. Day and Night buttons open the corresponding palette for editing
and preview. Light and Dark are presets for the selected palette.
Background, text and accent editors belong to the selected palette. Its detail
editors appear when split background is enabled.
The previous Quiet Time toggle migrates to Follow Quiet Time; other existing
palettes migrate to Manual Light without changing their RGB values.

The pinned SDK has no supported system appearance API. An existing Follow Pebble
Appearance choice stays saved and uses the last Manual Light/Dark fallback. Its
legacy option is disabled for new selection; the page explains the limit. An
unrelated Save retains it until the user explicitly chooses another mode.
The font choices belong to Dynamic’s watchface settings.
The page distinguishes a verified phone save from Applied on watch. A complete
native snapshot, persisted and read back with the exact revision, confirms the
latter. Transport ACKs and previous revisions do not. A phone-only save remains
pending across reopening; Retry and reconnect use the same transport queue.
Polling preserves unsaved drafts and never starts activity/source work.

### Black corners (Time 2)

Layout → Display → Black corners is off by default. It masks only the four
physical display corners in black, without adding a border or moving content.
The same mask works with both palettes and split backgrounds, independently
of Decorations. The option is hidden on Round 2, whose display is already round.

### Decorations

Layout → Decorations controls the reading rail and dividers, the line
between activities, and the small rules beside the rain strip. It defaults
on, is independent of the font selection, and does not change spacing,
readings, icons, activity content or functional page markers. The same
layout draws the same decorations for every font preset; the rails prefer
a shared anchor and move only to clear the actual text. Split colours
do not change their boundary when Decorations is toggled. The editor uses
one live preview for all presets rather than swapping in a baked stock image.

Colours → Custom decoration color gives the current Day or Night palette an
independent color for rails and separators. Turning it off restores the palette’s
automatic treatment without erasing the swatch. Readings, icons, rain drops,
activity progress and shake-page indicators still use their original colors.
Slate, Ember and Juniper use quieter surfaces and reserve color for accents and
fine lines. They set a complete color palette (including split details).
Choosing an updated preset is optional; previously saved colors are untouched.
Light and dark variants are always visible: either can be saved to whichever
Day or Night tab is being edited. Presets do not change the active appearance
rule, layout, font choices or Decorations on/off state.

### Fonts

The Fonts tab offers Dynamic Default, Pebble Classic (LECO), and Pebble
Modern (Teko). Classic uses the actual watch firmware LECO numerals for
the clock, countdown, numeric readings and numeric parts of dates. Dynamic
samples its installed font once, then draws the original marks at the
appropriate size with hard pixel edges. Text and units use native Gothic
Bold, selected by visible weight and available room rather than always
rounding down to the next firmware size. The weekday and LECO date share
a baseline with an explicit separator gap. Explicit role choices still win.
Modern uses bundled Teko SemiBold outlines for the clock and countdown,
and Roboto Condensed for utility text and readings. Neither preset needs
a font transfer. The browser approximates the watch’s native fonts.
Legacy Pebble OS selection opens as Pebble Classic. Presets update the
existing font draft, leave other settings and saved imports alone, and apply
through Save. Individual roles remain selectable.
Choosing a font updates the preview and leaves the list open to try another font.
An activity font previews a music title and artist. Dynamic Default uses the
original Fredoka clock and numeric values with Roboto Condensed supporting
text. Reset fonts clears the whole selection and its overrides. Pebble Bitham
and LECO are available for the clock, and Pebble Gothic is available throughout.
Stock fonts use the sizes supplied by the firmware.

Browse Google Fonts or import a TrueType or OpenType file up to 4 MiB in the phone settings.
The phone keeps reusable font imports. Save sends only the font packages
used by the four roles and the watch keeps one copy per font. If every role
has an override, the whole-watchface font can be reclaimed too. The last applied
typography remains visible during transfer and works after an offline restart.
Missing characters use a whole-watchface fallback when available, then Dynamic's
default font for the affected role. The preview uses sample data and approximates
system fonts. Its unchanged historical examples retain their original provenance.

## Native/phone verification

The review examples can be refreshed without editing the frozen packs. From a
local SDK setup, run `python3 scripts/capture-stage-matrix.py PLATFORM CANDIDATE
OUTPUT "$XDG_DATA_HOME" --matrix` for Emery and Gabbro in separate output
folders, then `python3 scripts/generate-stage-previews.py CANDIDATE EMERY_OUTPUT
GABBRO_OUTPUT`. Regenerate the Clay page with `node scripts/generate-config.cjs`.

The [native type checkpoint](native-type-checkpoint.md) records actual OS-size captures, locale lookup
fixtures, clock-pixel comparisons and their verification limits. The
[preferences checkpoint](ui-preferences-checkpoint.md) covers manual overrides,
palette migration and native application receipts.

Inspect actual affected compositions, full text, glyph/icon alignment, edges,
light/dark and relevant critical states. Keep the actual packaged native payload
and report hashes bound together. Preserve the accepted complete UI rather than
reintroducing a historical trial. Phone palette is independent of watch appearance.
Read [maintenance contracts](MAINTENANCE.md) before changing persistence, routing
or source lifecycle. Current build/QA commands are in [CONTRIBUTING](../CONTRIBUTING.md).

## Frozen evidence

[Version 0.18.2 evidence](qa/0.18.2/VALIDATION.md) belongs to its original
frozen build at `4b2c01246c93d8235469b8fadee88c77242491a0`. Routine development uses build/candidate and build/qa;
that output does not overwrite these records. Physical phone/watch checks and
fresh browser checks remain explicitly separate.


## Supporting text contrast

Supporting/help text uses the normal foreground colour rather than blended grey.
This keeps black text on white and white text on black readable without changing
type sizes or layouts. See the [contrast checkpoint](text-contrast-checkpoint.md)
for its original capture version and verification scope.

## Matching reading values

Both visible numeric reading homes use one shared size. Before measuring row
heights, the renderer chooses the largest point size within the face's existing
range that fits both complete values, units and required symbols. Measurement
and painting reuse the same per-slot fit, including optional-icon removal and
second-line units where captions allow them. Required captions retain their line.
Unfittable values use the existing overflow label rather than partial digits.
Empty, unavailable, text-only and bitmap-only homes do not reduce the other
home's numeric size. A single numeric home fits normally. The plan recomputes
with each value, text-size, activity and Peek layout. Supporting values, units and captions keep their existing respective roles;
the clock, face typography, palette and artwork remain unchanged.

The compact-layout implementation and current verification scope are recorded in
[the compact layout checkpoint](compact-layout-checkpoint.md).

## Music loading and saved Text Size

Music reserves its artwork home before the cover arrives and shows a music-note
symbol there. The image replaces that symbol without reflowing the title/artist.
Saved Text Size updates repaint the date, reading/supporting text and activity
text immediately; individual appearance keys and atomic settings both apply.
Track changes slide the painted old primary out left while the new primary
enters from the right. The secondary stays fixed. Old paint is bounded to the
existing transition and clears on expiry, privacy/focus changes and Peek.

See [music and Text Size verification](music-font-checkpoint.md) for candidate
hashes, regression checks, actual emulator frames and remaining device scope.

## Music artwork and artist wrapping

On Time 2, the primary music activity keeps its full-width song title above a 40×40 px
artwork home at x=10, bottom-aligned at y=216. Artist text starts at x=58 in the
remaining 132 px and uses the smaller music-artist role in the table above.
Follow Pebble and manual text sizes select the same profiles. Up to two artist
lines wrap from the beginning; useful comma breaks preserve provider punctuation,
and only the final line ellipsizes. The artist block shares the artwork's bottom
anchor, and measured accents/descenders can make its reserved row taller.

Round 2 fits the same hierarchy within its circular content bands; the Time 2
coordinates above are not a Round 2 geometry contract.

The title retains its font and an 8 px gap above the measured footer. In a tight
paired layout, the artwork and artist footer compact before yielding the
second activity to keep the primary title visible. Music-note and
artwork states reserve identical geometry, and both painted music blocks retain
their existing outgoing/incoming slide. Other activity layouts and fonts keep
their existing 28 px icon composition. Provider text, playback state, source
validity, privacy and navigation contracts are unchanged.

See the [music layout checkpoint](music-layout-checkpoint.md) for the candidate,
non-music pixel comparisons and native verification scope.


## Optional reading layouts and shake paging

The default remains the existing two-column face. Split clock/details adds an
independent lower background and text palette for day and night. Its boundary
sits halfway between the bottom of the clock ink and the top of the visible
reading ink, including symbols and images. It follows the current animated pose,
reading page, text size and Peek height. Empty homes do not reserve ink; with no
visible readings, the expected reading home supplies the fallback. Stacked rows put
identity/symbols on the left and complete numeric values and units on the right;
optional titles may yield space, required qualifiers and unavailable states may
not. Hiding reading titles does not hide Activities, units or state labels.

Shake paging is off by default. When enabled, global Pebble slots 1–2, 3–4 and 5
form three pages. Skip only pages with no selected slot; unavailable selections
remain visible. A page stays until the next gesture and resets on app restart.
The SDK tap/shake event is debounced for one second and ignored while covered or
in Peek. Changing pages reads the native cache, performs no source request or
persistence write, and invalidates measured/painted Activity roles before layout.
The five-slot host subscription is enabled only with this preference. Activity
text and cards never rotate. PebbleOS excludes watchfaces from its touch API.

Phone previews for these optional layouts are labelled approximate example-data
previews. The default 24 presets per shape are actual native captures. Source
and issue URLs are available in More & help.

The split renderer collects reading ink bounds during the ordinary paint pass,
then fills the clear upper panel and paints the clock/date on its own palette.
The phone example uses the same visual-gap rule with Canvas text ink metrics
([HTML TextMetrics](https://html.spec.whatwg.org/multipage/canvas.html#textmetrics));
older engines without ink bounds use font-size estimates. Phone examples remain
labelled approximate because they use browser fonts and example data.

The third Reading layout choice, **Four when idle**, opts into a compact 2×2
idle grid on Time 2 and Round 2. It keeps the selected pair in the first row;
activities and Timeline Peek use the ordinary two-reading composition. The extra
row returns after the idle transition settles. Columns remains the default and
Stacked rows remains selectable. Required qualifiers, source identity and
unavailable states retain measured space; the optional title setting still
applies. Grid supporting type uses 16/20/22 px for Small/Medium/Large, and values
fit at up to 28 px. The main clock retains its 80 px role and moves up 6 px.

Without shake, the grid reads global slots 1–4, collapsing to 1–2. With shake,
the selected pair stays first and the next configured pair fills the second row;
slot 5 keeps its empty partner. A single configured pair is never duplicated.
Transitions use native cached data, with no source refresh or persistence write.
The same midpoint rule measures all visible reading ink in the idle grid.

## Phone settings navigation

Dynamic opens on a shared watch preview above the Fonts, Colours and Layout tabs.
The Fonts tab includes text size. Layout groups readings, time format, animations
and status indicators. The Activities and Help & status rows open secondary screens.
All screens edit one mounted Clay draft. Back returns to the previous editor tab.
Reload saved restores the current screen with the confirmed settings.
Save reveals and focuses invalid fields. Draft changes reveal Save and Discard.
A verified phone save can still be pending on the watch. A compact status
shows the delivery result and recovery actions when needed.

The scene selector changes the preview independently of the draft.
Preview options expose the sample palette, reading pages when shake is enabled,
and a watch selector when WatchInfo is unavailable. On Colours the preview
follows the edited palette. Phone disconnected previews the crossed-out Bluetooth
badge on that palette. The watch shows the badge while it has lost its phone
connection and clears it on reconnect. Turning off Status indicators also
hides the badge in the preview. Choosing a clock, date or reading font shows idle.
Day-only DYN1 import/export stays in its own disclosure and retains its format.

Activity priority has a compact numbered list. Reorder exposes existing drag,
keyboard and move-button controls. Notification controls appear together only
when enabled. Setup guidance and snapshot connection diagnostics live in Help & status. Background status updates preserve focus.

`npm run check:settings-browser` runs the actual generated page in an installed
Chromium with a simulated Pebble bridge. Reports and screenshots are written to
ignored `build/qa/settings-ux/`; they do not establish real Android coverage.
