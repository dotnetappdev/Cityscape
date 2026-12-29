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

# The movement in this folder

`motion.bin` holds how people walk, run, stand about and talk. It was made by `tools/people/motion.py`
from recordings of real people in the Carnegie Mellon University motion capture library, in the BVH
conversion by Bruce Hahne (cgspeed.com). Neither the university nor he places restrictions on its use,
except that the recordings may not be sold on their own, even converted.

The data used in this project was obtained from mocap.cs.cmu.edu. The database was created with funding
from NSF EIA-0196217.

Delete `motion.bin` and people go back to steps worked out by hand.

# The photographed people in this folder

`cast.bin` to `cast4.bin` hold whole people in their own clothes, made by `tools/people/cast.py`
from the [Microsoft Rocketbox](https://github.com/microsoft/Microsoft-Rocketbox) avatar library. Weapons are
left out. The badges of one uniform have been changed to read POLICE. Delete the four files and everyone goes back to the MakeHuman bodies.

MIT License

Copyright (c) 2020 Microsoft

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
