# iPlayLaserforce Data

This document describes how to fetch member details from the
[iplaylaserforce.com](http://iplaylaserforce.com/) web backend.

In `live_renderer`, this is implemented by `IPlayLaserforceFetcher` in
`src/live_renderer/iplaylaserforce/`. `LiveStateStore` extracts each player's
3-part `member_id` (from `lflive` `entity_id` such as `@4-1-101` or `lfstats`
`ipl_id`), and `MainControlWindow` automatically fetches and caches
`MemberDetails` per `member_id` onto `PlayerSnapshot::member_details`.

## Member Details

### Request

Member details are retrieved via an HTTP `POST` request with form-encoded
(`application/x-www-form-urlencoded`) parameters:

- **URL**: `https://v2.iplaylaserforce.com/memberDetails.php`
- **Method**: `POST`

Form parameters:

| Parameter      | Value              | Description                                   |
| -------------- | ------------------ | --------------------------------------------- |
| `requestId`    | `"1"`              | Request identifier echoed in the response.    |
| `regionId`     | `"9999"`           | Fixed region query scope.                     |
| `siteId`       | `"9999"`           | Fixed site query scope.                       |
| `memberRegion` | `<int>` or `"0"`   | Member ID region part (`0` if using `token`). |
| `memberSite`   | `<int>` or `"0"`   | Member ID site part (`0` if using `token`).   |
| `memberId`     | `<int>` or `"0"`   | Member ID number part (`0` if using `token`). |
| `token`        | `<string>` or `""` | Player entity ID (`""` if using member ID).   |

A caller must supply either a dashed/split 3-part member ID
(`memberRegion-memberSite-memberId`, e.g. `1-23-456`) or a non-empty `token`
(entity ID). When `token` is used, `memberRegion`, `memberSite`, and `memberId`
are set to `"0"`.

### Response

The endpoint returns a JSON object with `requestId` and a `centre` array
containing one entry per center the member has played at.

#### Top-Level Fields

- `requestId` (`int`): Echoed request identifier.
- `centre` (`array<object>`): List of per-center member records.

#### Center Object Fields

- `name` (`string`): Center name and location.
- `codename` (`string`): Player's codename at that center.
- `avatar` (`string`): Avatar identifier string.
- `joined` (`string`): Date the member joined the center (`YYYY-MM-DD`).
- `missions` (`int`): Total missions played at that center.
- `skillLevelNum` (`int`): Numeric skill level at that center.
- `skillLevelName` (`string`): Skill level name at that center (e.g.
  `"Recruit"`, `"Gunner"`, `"Journeyman"`, `"Titan"`).
- `summary` (`array<array>`): Per-gametype breakdown at that center. Each
  element is a 5-element array
  `[game_type, missions, last_played, best_score, avg_score]`:
  - `[0]` (`string`): Game type name (e.g. `"Space Marines"`, `"Standard"`,
    `"LaserBall"`, `"Other"`).
  - `[1]` (`int`): Number of missions played in that game type.
  - `[2]` (`string`): Timestamp of the last mission played
    (`YYYY-MM-DD HH:MM:SS`).
  - `[3]` (`int`): Highest score in that game type.
  - `[4]` (`int`): Average score in that game type.

#### Example Response

```json
{
  "requestId": 1,
  "centre": [
    {
      "name": "Invasion Laser Tag, San Marcos, CA, US",
      "codename": "EboMike",
      "avatar": "118",
      "joined": "2018-01-27",
      "missions": 1610,
      "skillLevelNum": 7,
      "skillLevelName": "Titan",
      "summary": [
        ["Space Marines", 747, "2026-12-06 21:58:18", 13242, 5518],
        ["Standard", 449, "2026-06-26 21:13:19", 25384, 16386],
        ["Other", 390, "2026-12-03 20:28:00", 120425, 23767],
        ["Counter Strike", 16, "2026-08-16 20:39:57", 100, 38],
        ["Capture The Flag\\/DM", 6, "2025-12-28 18:42:07", 62, 27],
        ["Holiday", 2, "2026-09-09 18:09:35", 13520, 12980]
      ]
    },
    {
      "name": "The Fun Warehouse, Syracuse",
      "codename": "EboMike",
      "avatar": "118",
      "joined": "2025-01-12",
      "missions": 182,
      "skillLevelNum": 1,
      "skillLevelName": "Gunner",
      "summary": [
        ["Space Marines", 155, "2026-11-04 23:30:29", 10802, 4427],
        ["Other", 24, "2026-11-01 18:04:51", 16903, 2614],
        ["Standard", 2, "2025-01-13 11:07:14", 9073, 8513],
        ["D and D ", 1, "2026-11-04 22:58:43", 21561, 21561]
      ]
    }
  ]
}
```

## Center Short Names

`CenterShortNames` (`src/live_renderer/iplaylaserforce/center_short_names.hpp`)
maintains a lookup dictionary mapping verbose `memberDetails.php` center names
to concise short display names used by `{player_top_center_1}` through
`{player_top_center_3}` (falling back to the original center name when no
mapping exists).
