# Shared themes

A theme is one JSON file. Add one in Settings, Themes, from a link or a file;
Export there writes the theme in use as one. An installed theme can't be edited,
but a duplicate of it can.

```json
{
    "name": "Sunset",
    "author": "You",
    "version": "1",
    "updateUrl": "https://raw.githubusercontent.com/you/sunset/main/theme.json",
    "look": {
        "themeMode": "dark",
        "themeBackground": "https://i.imgur.com/example.png",
        "themeColours": {
            "page": "#1a1030,#400a2a@45",
            "accent": "#ff9040"
        },
        "themeRadius": 8
    },
    "icons": {
        "general": "https://raw.githubusercontent.com/you/sunset/main/general.svg"
    }
}
```

`name` and `look` are required.

Every link has to be `https`. The theme itself and its `updateUrl` have to be on
GitHub (`github.com`, `raw.githubusercontent.com`) or jsDelivr
(`cdn.jsdelivr.net`); pictures and icons can also be on Imgur (`i.imgur.com`).
Stud refuses a theme with any other link.

## Updates

Stud reads `updateUrl` when it starts and installs the theme again when
`version` there is different. The name it was given in Settings stays, and a
duplicate of it is left as it is.

## `look`

The settings of the Themes page by their names in `~/.config/stud/config.json`:
those that start with `theme` or `logo`, and `glow`, `loadingLayout`, `loadingPosition`, `welcomeLayout`, `settingsLayout`,
`studTexture`, `studGradient`, `studAnimation`, `studSpeed`, `studDepth`,
`studBlend` and `studRadius`. What a theme leaves out is as Stud has it. Other
settings are ignored.

`themeSwitch` is `block`, `pill`, `thin`, `filled` or `tick`, and `themeSlider`
`block`, `round`, `filled`, `line` or `raised`.

`themeBackground`, `themeOverlayTexture` and `themeButtonTexture` are links to
PNG, JPEG, WebP, GIF or SVG pictures.

`themeParallaxLayers` is a list of pictures that scroll sideways over the
background, the farthest first. `speed` is in pixels a second, to the right, or
below 0 to the left:

```json
"themeParallaxLayers": [
    { "picture": "https://i.imgur.com/hills.png", "speed": -20 },
    { "picture": "https://i.imgur.com/trees.png", "speed": -60 }
]
```

`themeParallaxSpeed` is a percentage of all their speeds.

Each is as high as the window and repeats sideways, so one that joins up with
itself looks best, transparent where the ones behind should show.

## `themeColours`

`#rrggbb` or `#aarrggbb`. Several with commas between them are a gradient, and
`@` with degrees after them is its direction: 0 goes right, 90 down.

| Name | |
|---|---|
| `page`, `grid` | the background and its grid lines |
| `titleBar` | title bars |
| `menus` | menus and tooltips, as the title bars until given a colour |
| `cards`, `categories`, `lists`, `fields` | surfaces |
| `buttons`, `buttonsHovered`, `buttonsPressed` | buttons |
| `accent`, `accentHovered`, `selection` | what is chosen or active |
| `lines`, `outlines`, `shadows` | edges |
| `text`, `textSecondary`, `textMuted` | text |

`themeGradients` switches each of these on or off as a gradient, and also
`stud` and `title`, such as `{"buttons": true, "stud": false}`. A surface that is
on with one colour or none fades towards the accent, `themeGradientDirection`
degrees round. One left out is a gradient if it was given several colours.

`grid`, `lists`, `accentHovered`, `lines`, `outlines`, `shadows` and the text
colours take one colour.

## `icons`

Links by the name of the icon they replace. An icon keeps its own colours; one
named with `-symbolic` after it takes the colour of the text beside it. A folder
of PNG or SVG files with these names is an icon pack for a custom theme.

- Categories: `general`, `graphics`, `discord`, `themes`, `roblox`, `history`,
  `fflags`, `studio`, `debug`, `about`
- Buttons: `configure`, `document-export`, `document-import`, `document-open`,
  `document-edit`, `document-save`, `document-save-as`, `edit-clear`, `edit-clear-history`,
  `edit-copy`, `edit-delete`, `edit-undo`, `folder-documents`, `folder-open`,
  `github`, `help-about`, `list-add`, `media-playback-start`, `text-x-generic`,
  `tools-wizard`, `view-refresh`
