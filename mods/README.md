# Adding your own buildings

Put a `.txt` file in this folder, or in the `mods` folder beside your saved
cities, and start the game. Your buildings appear in the toolbox you pick.
Settings shows how many mods loaded and explains anything it could not read.

`example.txt` has a clock tower made from pieces and a cafe copied from a shop.

```
[clock_tower]                  # an id: letters, numbers and _
name    = Clock tower
about   = Keeps the town on time.
toolbox = parks                # buildings farming power water services schools parks transport industry
size    = 1 1                  # tiles across and deep, up to 12
cost    = 600
running = 3                    # an hour
service = leisure              # none police fire health education leisure faith
reach   = 14                   # in tiles
box     = 0 0 0  0.6 2.2 0.6  A9A08E
```

## Looks

Use pieces, or copy an existing building with `like = grow_com_shop` first and
then change what you want.

A piece is `x y z`, then `width height depth`, then a colour, and a turn in
degrees if you like. The middle of the plot is 0, a tile is 1 wide, and a
storey is about 1.05 high. The front faces +z. `y` is the bottom of the piece.

Pieces: `box` `stone` `brick` `cylinder` `ball` `roof` `window` `light` `tree`.
A `light` glows after dark.

## Numbers

`floors` `homes` `jobs` `level` `power_makes` `power_needs` `water_makes`
`water_needs` `sewage` `pollution` `noise` `nice_to_live_near` `colour`
