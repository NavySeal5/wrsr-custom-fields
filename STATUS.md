# Custom Fields mod status

## Installed version

Status as of 12 December 2026. Custom Fields Probe **0.9.11** is installed in the live `tesmioloader\plugins` folder and staged in `media_soviet\workshop_wip\3850340077` for the next Workshop update. The installed DLL, the staged DLL and the local build have the same SHA-256 hash. The published Workshop item is still 0.9.10. Version 0.9.11 is not tested in game.

- Game build in use is Workers & Resources: Soviet Republic 1.2.0.9 (Steam build 26953348).
- The project uses TesmioLoader 0.4.6 with API 4.
- Live DLL is `D:\SteamLibrary\steamapps\common\SovietRepublic\tesmioloader\plugins\CustomFieldsProbe.dll`.
- Live log is `D:\SteamLibrary\steamapps\common\SovietRepublic\tesmioloader\tesmioloader.log`.
- Run `./build.ps1` in the project folder to build `build/CustomFields.dll`. See [README.md](README.md) for the build requirements.

## Field placement and saves

- Select any stock field size or a Workshop field with the game's field type and a usable road connection. Align the entrance with the road and press **F8** to fix its position. Click to add points, use **Backspace** to remove the last point, and press **Enter** to close the outline. Check the white outline and yellow entrance marker, then click to place the field. Press **Enter** again to edit, or **Esc** to cancel.
- Draw past the stock footprint, including past the size of the stock large field. You can extend the outline away from the entrance and to either side. The current limits are 256 points and 16,384 cells in the rectangular grid that contains the outline. Each cell is 10 m × 10 m.
- The game checks terrain and obstructions. It can trim blocked cells from a field that stays connected to the entrance. In a road test that split the field in two, the plugin showed a red warning and the player saw no field. The log could not confirm removal of the temporary field.
- The game saves the occupied cells. The plugin saves the drawn outline in `custom-fields.dat` in the same save slot and restores it for later field updates. The player confirmed an L-shaped field followed the drawn outline, supported tractors, harvesters, and crop trucks, and kept its shape after reload. An expanded field also survived reload. A later log confirmed that the plugin restored all three saved outlines in one republic.
- The plugin now requests a field update when a new building overlaps the drawn outline beyond the original footprint. The game then applies its obstruction rules. A live test of this change is pending.
- Version 0.9.5 adds an index for collision checks near expanded fields. Version 0.9.6 speeds up the comparison of old and new field cells during rebuilds.
- In an in-game test of 0.9.7, a large field took about 750 to 813 ms to rebuild. With 0.9.8, the main mesh pass also used the index. Rebuilds took 109 to 110 ms, and the player reported a much shorter pause.
- Version 0.9.10 skips detail work outside the field outline. It corrects the native address that caused 0.9.9 to crash when it kept a field cell. The x64 build and local tests passed. In the repeated road test, the game completed two rebuilds in 96 to 97 ms and kept all 8,062 cells. Each rebuild skipped detail work for 3,061 cells outside the outline.
- Version 0.9.11 chains behind a redirected tool-info call (EXE+0x4A8FC7) or placement call (EXE+0x3313C8). MoveNode 0.5.0 redirects the tool-info call before Custom Fields starts, which made 0.9.10 log `custom-fields-draw disabled: game binding check failed`. The plugin now accepts a call that points outside the game image and calls that target as its original. A call that points to a different address inside the game image is still refused. The x64 build and local tests, including `tests/call_target_test.cpp`, passed. This change was built but not tested in game. Check that the log has `already redirected by another plugin` and no `disabled` message with MoveNode 0.5.0 installed, and that field drawing and the MoveNode tool both work.

## Farm vehicle limits and work rate

The sowing and harvesting limits use the field area shown by the game. A tractor or harvester reserves a slot while it waits to leave the farm, while it travels, and while it works.

| Field area | Sowing tractors or harvesters per field |
| --- | ---: |
| Less than 5 ha | 1 |
| 5 ha to less than 10 ha | 2 |
| 10 ha to less than 15 ha | 3 |
| 15 ha to less than 20 ha | 4 |

The limit increases by one at each additional 5 ha. Each machine that starts work adds its rate to the field's total work rate. The game still controls how fast individual vehicles move.

In a live test with 0.9.3, the farm sent five tractors to a 4.81 ha field. The plugin used the harvesting mode value to identify sowing tractors, so those tractors did not count toward the sowing limit. Version 0.9.4 uses the game's sowing and harvesting mode values. The local dispatch and work-rate tests passed with those values. An in-game test of 0.9.4 is pending.

## Open in-game checks

1. Assign one 6 to 9 ha field to a farm with at least three tractors, three harvesters, and crop trucks. Check that the farm sends no more than two tractors for sowing and no more than two harvesters for harvesting at the same time. Check `custom-fields-work sowing` and `custom-fields-work harvesting` in the live log for the number of machines that contribute, the combined work rate, and the change in field progress.
2. Place a small building entirely inside the part of a field that extends past its stock footprint. Check that the field clears under the building. Look for `building placement requested updates` and `update boundary applied` in the log.
3. Use a stock small field and a Workshop field to draw beyond their stock footprints. Check placement and reload for each asset. Repeat the disconnected-road test and check the log for confirmation that the temporary field was removed.
4. With 0.9.10, load a disposable republic with a very large custom field. Place a short road just outside the original entrance and check the response time. Then place a building that overlaps the expanded edge and check that the field clears under it. Repeat after reloading the save. Look for `expanded field rebuild took` in the log.

## Launch with field drawing enabled

Exit the game. Run the launch script from the project folder in PowerShell.

```powershell
.\launch.ps1
```
