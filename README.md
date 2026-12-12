# Custom Fields for Workers & Resources: Soviet Republic

Set a road entrance, then paint the area for a field. Review the area to create one field that farm vehicles can sow and harvest. The entrance is a preview until you place the field.

## Custom field placement 0.9.11

Select a small, medium, large, or modded field. The game definition must have the field type and a road connection. The plugin reads the model bounds and uses the first usable road connection as the entrance. Set the entrance, hold the left mouse button and drag to paint, then review and click to place the field. Hold Ctrl and drag with the left mouse button to erase cells. The preview uses 10 m cells and shows the estimated area in hectares. The estimate is before the game checks terrain and obstructions, so the final area can be smaller. The painted area must be connected, reach the entrance, and have no holes.

The colored cursor outline shows the brush area. Use the scroll wheel to change its size. You can also press **[** to make it smaller or **]** to make it larger. In draw mode, an information panel at the top left of the screen shows the controls, the brush width in cells, the estimated area, and any error messages. The panel has a dark background and a border. If the screen is too small for the panel, the same information shows as plain text. The available brush sizes are 1, 3, 5, 7, and 9 cells per side.

To paint a rectangle, hold **Shift** and drag with the left mouse button from one corner to the opposite corner. The rectangle uses the selected cells as its corners, regardless of brush size.

You can paint past the original guide with any field size. Extend the field away from the road entrance or to either side. The entrance stays fixed. The guide expands as you paint. The outline supports up to 256 corners and 16,384 cells in the rectangular grid around the draft. A cell is 10 m by 10 m, or 0.01 ha. The road side of the entrance stays outside the drawing area.

The rebuild routine at RVA `0x13AF20` reads the mesh bounds and divides the width and length by 10 m to determine the grid size. The plugin gives the grid and the area calculation the expanded bounds for the current field. The stock mesh stays the same. The reload routine reads the expanded grid from the saved field cells.

### Test field placement from a drawn boundary

Exit the game. Run the launch script from the project folder in PowerShell.

```powershell
.\launch.ps1
```

1. Open a disposable republic. Find clear, level ground next to a road. Select a field. Align its entrance with the road and press **F8**.
2. Move the cursor over the ground and check the colored brush outline. Use the scroll wheel to change its size. Drag with the left mouse button to paint a broad L-shape that reaches the yellow **Road entrance** marker. Paint past the far edge and one side of the original guide. Check that the guide expands and the hectare estimate changes. Hold Ctrl and drag with the left mouse button to erase cells. Press **Enter** to review.
3. Check the outline. Click once on the map to place the field at the pinned entrance. The field should follow the outline on the 10 m grid. Press **Enter** again before placement to edit, or **Esc** to cancel.
4. Select the field from its far end. Assign it to a farm. Check that vehicles work in the part outside the original guide. Save under a new name, then reload. Check that the field has the same shape.

Press **F8** to start drawing and show the yellow entrance arrow. Pan and zoom while you draw and review the field. Check that the solid white boundary and its dark border stay clear over roads and buildings. Move one corner out of view. The part of each edge in view must stay visible.

Repeat with a stock small field and a Workshop field. Save and reload both in the same republic. The companion format in 0.8.0 stores the asset identifier for each field. It also reads companion files from 0.7.x.

### Test building placement in an expanded field

1. Draw a field that extends well past its original guide. Place it in a test republic.
2. Place a small building entirely in the extension. Leave enough open ground around it for the field to stay connected.
3. Check that the field clears under the new building. The log should show `building placement requested updates` followed by `update boundary applied`.

The plugin checks the new building against drawn outlines and uses the game's field update queue. The field rebuild applies the native obstruction rules.

Version 0.9.5 indexes the cells in expanded fields after placement, reload, and field updates. The index limits the cells that the game checks for nearby obstructions. The game still checks the original field footprint and uses its own distance calculation for the selected cells.

Version 0.9.6 speeds up rebuilds of expanded fields. It compares old and new cell positions, then keeps the removed cells in their original order for the game's cleanup. The log shows the rebuild time and whether it used the faster scan.

Versions 0.9.7 and 0.9.8 use an index in both mesh passes that look for neighboring cells. The game still uses its own distance calculation to check each candidate.

Version 0.9.10 skips detail sampling for cells outside the drawn outline during an expanded field update. The game still checks obstructions and updates the cells inside the outline.

Version 0.9.11 works with MoveNode 0.5.0. If another plugin has already redirected the tool-info call or the placement call, Custom Fields chains behind that redirect instead of refusing to start drawing. It does this only when the new call target is outside the game image. The log shows `already redirected by another plugin` for each chained call.

### Configuration

Copy [CustomFields.ini](CustomFields.ini) beside `CustomFields.dll` in `tesmioloader/plugins`. The matching names let the launcher show the settings button. Restart the launcher to refresh its plugin list, and restart the game after you change a setting. The file sets the maximum drawing grid width or length in metres, enables or disables machine scaling, sets the hectares per extra machine and the maximum machines per work type, and sets the draw key. The drawing dimension defaults to 4,000 m and can be set from 10 to 4,000 m. For the draw key, enter a letter, a digit, F1 to F12, CTRL or ALT. You can combine them, for example `CTRL+O` or `ALT+F7`; letter case does not matter. The default is F8. The machine limit defaults to 5 and can be set from 1 to 63. Values outside the supported range are limited to that range. The existing 16,384-cell grid limit also applies. If you have settings in the old `custom-fields.ini`, rename that file to `CustomFields.ini` to keep them. The plugin also reads the old file as a fallback; values in `CustomFields.ini` take precedence.

### Test field work with several machines

The farm can send one sowing tractor or harvester to a field below 5 ha. It can send two from 5 ha to below 10 ha, three from 10 ha to below 15 ha, and one more at each 5 ha mark. The plugin uses the game's field area. An assigned machine reserves a slot while it waits to leave the farm, while it travels, and while it works. The game's crop and seasonal checks still apply. Start the dispatch test with all machines at the farm and no existing field assignments for the machines.

1. Connect a farm by road to one field of 6 to 9 ha. Assign that field to the farm.
2. Provide at least three tractors, three harvesters, and crop trucks. Check that the farm sends two tractors during sowing and two harvesters during harvest.
3. Check the Tesmio log for `custom-fields-work sowing` and `custom-fields-work harvesting`. These lines show how many machines are at the field, how many contribute, the rate before and after the mod adds their work, and the change in field progress. A `custom-fields-work waiting` line shows that no machine work occurred in that update.
4. Repeat with a field below 5 ha and then with a field of 10 to 14 ha. Check for limits of one and three machines. Count the machines with the field as their destination, including those still at the farm or on the road.

### Test saved outlines and blocked placement

1. Use 0.7.0 to draw and place a new field in a disposable republic. Use **Save As** to make a named test save. Reload it, then place or remove a short road near the field to cause a rebuild. The field should stay inside the outline you drew. Check that the log shows `custom-fields-save wrote 1 boundaries`, `restored 1 of 1 boundaries`, and an `update boundary applied` record. Repeat with an autosave to check that path.
2. Keep the entrance clear. Draw one long rectangle across a straight road, with the entrance at one short end. The road must cross both long edges and extend past them, so no part of the field connects around it. Press **Enter**, then click to place. If the road splits the usable cells, the tool should remove the provisional field, keep the draft open, and show the reason. The log should show `removed the provisional field`. Check that the road and existing nearby fields stay in place.

The game stores the occupied cells. The plugin writes the outline to `custom-fields.dat` in the same save slot after the native save completes. It checks the saved building slot, type, and transform before it restores an outline. It also checks the companion checksum and hashes of the native header and building save data. A manual save, Save As, or autosave writes the companion. Use the same launch command when you reload. Fields first placed in 0.6.0 or earlier have their saved cells. To save their original outlines, place them again with this build.

When an obstruction leaves too little usable ground, the plugin uses the game's field-removal routine on the provisional field. The draft stays open when removal succeeds. If the game keeps the provisional field, the tool warns you to check the entrance.

The local checks passed for geometry, a disconnected field update, saved outline encoding, and refusal of mismatched or damaged saved data. The 0.7.0 game log confirmed that the game saved and restored one boundary on two reloads. Subsequent updates trimmed that field as obstructions changed and restored its 196 cells when the ground cleared. The player also confirmed that a separate field could sit next to a road and building. Its placement retained 333 of 401 candidate cells. Provisional field removal remains unverified.

The 0.7.0 road-crossing test used a 53 × 19 grid. The stock scan returned the first 30 columns, and the mod accepted 501 cells. Version 0.7.1 allowed the scan to continue past blocked cells and empty columns. In a 49 × 24 test, a separate preliminary check stopped the scan after 29 columns. The mod accepted 604 cells.

Version 0.7.2 lets the per-cell scan continue when the preliminary check would stop a drawn field. The local test confirms that the clipped half alone passes validation and that the full set of usable cells on both sides fails validation. In game, the scan continued past the road and rejected the disconnected outline. The player saw a red message and no field. The log shows that the plugin could not confirm provisional field removal.

### In-game results for 0.6.0

The player reported that drawing beyond the stock footprint worked. The log records a 45 × 56 grid and 1,575 retained cells from 2,520 candidates. Two updates retained all 1,575 cells. The expanded field survived reload.

### In-game results for 0.4.0

The MSVC x64 build and local geometry tests passed.

| Check | Result |
| --- | --- |
| Place a drawn L-shaped field | Pass. The player confirmed that the field followed the drawn boundary. The log shows six points, 35 estimated cells, and 34 cells retained from the game's 144 candidates. |
| Use the field with farm vehicles | Pass. The player confirmed normal vehicle access and operation. |
| Rebuild the field before reload | Pass. The log shows that two field updates retained the same 34 cells. |
| Save and reload | Pass. The player confirmed that the shape survived reload. Both reload records show 34 cells and the same bounds. |
| Change nearby terrain or roads after reload | Pending. |

### Drawing preview results

In 0.3.0, the log recorded the pinned entrance, clicked points, and closed boundaries. The player could see the status text only. In 0.3.1, the player confirmed that the game interface displayed the outline, but the contrast was low. Version 0.3.2 added a thicker white boundary with a dark edge and a yellow entrance marker.

## L-shaped prototype 0.2.0

`CustomFields.dll` records the count and coordinate bounds of the samples that the game uses to rebuild a field. In a test session, it can also remove the corner far from the entrance of a standard medium field. The cut follows the rotation of the field. This build uses a fixed shape.

Use Workers & Resources 1.2.0.9, Steam build 26953348, and TesmioLoader 0.4.6 with API 4. The plugin checks the game build and the instructions at both hook sites.

The cut is active only if the launcher receives `CUSTOM_FIELDS_TEST_CENTER`. The plugin applies it to standard medium fields whose center is within 18 m of that point and whose base height is within 5 m. Use a disposable republic during that session. The prototype applies the fixed cut again when the game reloads a field at the test location. Custom boundaries do not have a save format yet.

## Build

Run `./build.ps1` from the project directory with Visual Studio 2022 and the x64 C++ tools installed. The script uses the TesmioLoader header in the adjacent Earthworks checkout by default. To use a different SDK checkout, pass `-SdkDirectory` with the path to its `src` directory. The script writes `build/CustomFields.dll`.

## Test field placement, farming, and loading

1. Exit the game. Start the updated plugin with these PowerShell commands. The coordinates come from the first clear field in the probe test.

   ```powershell
   $game = 'D:/SteamLibrary/steamapps/common/SovietRepublic'
   $loader = Join-Path $game 'tesmioloader'
   $previous = $env:CUSTOM_FIELDS_TEST_CENTER
   try {
       $env:CUSTOM_FIELDS_TEST_CENTER = '-4723.70,11.66,4365.80'
       Start-Process -FilePath (Join-Path $loader 'tesmiolauncher.exe') -WorkingDirectory $loader -WindowStyle Hidden -ArgumentList @('--game', (Join-Path $game 'SOVIET64.exe'), '--dll', (Join-Path $loader 'tesmioloader.dll'), '--nogui')
   } finally {
       $env:CUSTOM_FIELDS_TEST_CENTER = $previous
   }
   ```

2. Load the disposable `testfield` save from the probe test. The first clear field should have one corner removed. For that field, expect a `144 -> 106 cells` record. The other fields should keep their previous shapes.
3. In the disposable republic, remove the L-shaped field. Place a medium field at the same location and rotation. The placement preview should show the cut. Confirm placement. Examine the road entrance and the cut corner.
4. Connect the field to a farm by road and assign it to the farm. Check that a tractor enters and sows it, a harvester enters and harvests it, and crops stay within the L-shaped boundary. Check that both vehicles can leave the field.
5. Save under a new name. Reload that save in the same game session. Check the boundary again. If you also test a game restart, use the same commands to enable the cut again.
6. If a check fails, record the step and the result. The log shows `L-shape: applied` and the cell counts when the filter runs.

   ```powershell
   Select-String -LiteralPath (Join-Path $loader 'tesmioloader.log') -Pattern 'custom-fields-probe.*L-shape' | Select-Object -Last 40
   ```

To update or remove the plugin, exit the game first. Replace or remove `CustomFields.dll` in the TesmioLoader `plugins` directory. If `CustomFieldsProbe.dll` is also present, remove that old file to prevent the loader from loading both copies.

## Native field data

- The three standard field definitions specify road access and vehicle stations. They have no boundary parameter.
- In build 26953348, the placement routine at RVA `0x2D77C0` calls the field rebuild at RVA `0x13AF20`. The rebuild generates a list of 12-byte position records at building offset `0xE60`. It compares the count with the full grid count before it updates field data and generates more geometry. The game also calls the rebuild during loading.
- At RVA `0x13C54D`, the rebuild has collected its field cells and is about to compare their count with the full grid. The plugin applies the cut at this point. It checks that each cell has a group of 49 detail samples and moves each retained cell with its full group.

Probe 0.1.0 recorded 144 samples for the first clear field and 89 for the road-clipped field. Both counts and bounds matched after reload. Read-only inspection of the `testfield` save confirmed that each of the 144 cells had a group of 49 detail samples in the same order. The fixed cut retained 106 of those cells in the local calculation.

Prototype 0.2.0 compiles with MSVC x64. The local geometry test passed for a rotated cut, detail group order, a mismatch, and a cut that would remove every cell.

## In-game results for 0.2.0

| Check | Result |
| --- | --- |
| Load the initial field | Pass. The log shows that the cut retained 106 of 144 cells. |
| Remove and place the field again | Pass. The placement and update records show the same 106-cell result. |
| Vehicle access | Pass. The player confirmed that tractors, harvesters, and trucks could use the field. |
| Save and reload in the same session | Pass. The player confirmed that the shape stayed the same. The log shows 106 cells with the same coordinate bounds as the replacement field. The filter removed zero cells on reload. |
| Reload in a new game session with the cut disabled | Pending. |
