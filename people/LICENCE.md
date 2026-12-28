# The bodies in this folder

`people.bin` holds the human bodies, faces, skin, hair and clothes used in the game. They come from
the core assets of [MakeHuman](http://www.makehumancommunity.org/), made by the MakeHuman team and
released by them into the public domain under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).
You may use them for anything, with no need to credit anyone. We credit them anyway, with thanks.

- Shapes and targets: <https://github.com/makehumancommunity/makehuman>
- Skins, hair and clothes: the same core set, from the `makehuman-data` package on npm
- The same core skins, hair and eyes at full size, from the `ara3d-data` package on npm (also CC0)

Only the team's own core items are used, none from the community collections, which have licences of
their own. None of MakeHuman's program code, which is under the AGPL, is in this game.

`tools/people/bake.py` makes `people.bin` from those files, and `tools/people/fine.py` makes `fine.bin`, the close-up cloth and hair. Logos on the shirts are painted out.
Delete the folder, or start with `--plain-people`, and the game draws its own simpler people instead.
