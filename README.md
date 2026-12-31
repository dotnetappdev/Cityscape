# Cityscape

A city building game in C++ — farmland, roads, zoning, utilities, services and
traffic, in the spirit of SimCity and Manor Lords.

The trees, buildings, vehicles, textures and sounds are all made in code as the
game runs. Two things are imported: the Inter typeface, and the bodies, faces,
hair and clothes of the people, which are [MakeHuman](http://www.makehumancommunity.org/)'s
public-domain assets, shaped, dressed and posed by the game.

[![Watch the trailer](docs/images/trailer.jpg)](docs/trailer.mp4)

[Watch the trailer](docs/trailer.mp4): 72 seconds, all filmed in the game. [Film it yourself](#filming)
on your own graphics card.

![The city](docs/images/town.jpg)

| | |
| --- | --- |
| ![Bowling on lane 3](docs/images/bowling.jpg)<br>Bowling on lane 3 | ![Down the lane, on to the pins](docs/images/bowling-pins.jpg)<br>Down the lane, on to the pins |
| ![Hiring shoes](docs/images/bowling-desk.jpg)<br>Hiring shoes | ![The bowling alley](docs/images/bowling-alley.jpg)<br>The bowling alley |
| ![At the cinema: The Last Road](docs/images/inside-cinema.jpg)<br>At the cinema: The Last Road | ![Star Harbour](docs/images/cinema-space.jpg)<br>Star Harbour |
| ![Meet Me at Six](docs/images/cinema-romance.jpg)<br>Meet Me at Six | ![Bounce](docs/images/cinema-cartoon.jpg)<br>Bounce |
| ![The multiplex](docs/images/multiplex.jpg)<br>The multiplex | ![The drive-in, after dark](docs/images/drive-in.jpg)<br>The drive-in, after dark |
| ![The main menu](docs/images/main-menu.jpg)<br>The main menu | ![A round of golf](docs/images/golf-play.jpg)<br>A round of golf |
| ![Mini golf: the windmill](docs/images/mini-golf.jpg)<br>Mini golf: the windmill | ![Mini golf: the volcano](docs/images/mini-golf-volcano.jpg)<br>Mini golf: the volcano |
| ![The whole course](docs/images/mini-golf-course.jpg)<br>The whole course | ![The end of a golf swing](docs/images/golf-finish.jpg)<br>The end of a golf swing |
| ![The bowling alley from the street](docs/images/bowling-window.jpg)<br>The bowling alley from the street | ![The gym from the street](docs/images/gym-window.jpg)<br>The gym from the street |
| ![Mini golf under the lights](docs/images/mini-golf-night.jpg)<br>Mini golf under the lights | ![The driving range at night](docs/images/driving-range-night.jpg)<br>The driving range at night |
| ![Face to face in the evening](docs/images/people-evening.jpg)<br>Face to face in the evening | ![Some of the people](docs/images/people-faces.jpg)<br>Some of the people |
| ![People at work, seen through the glass](docs/images/rooms-office.jpg)<br>People at work, seen through the glass | ![Flats at night](docs/images/rooms-night.jpg)<br>Flats at night |
| ![A school at work](docs/images/rooms-school.jpg)<br>A school at work | ![Wards in the hospital](docs/images/rooms-ward.jpg)<br>Wards in the hospital |
| ![Walking round a grocer's](docs/images/shop-grocer.jpg)<br>Walking round a grocer's | ![A clothes shop](docs/images/shop-clothes.jpg)<br>A clothes shop |
| ![A bookshop in the evening](docs/images/shop-books.jpg)<br>A bookshop in the evening | ![A cafe](docs/images/shop-cafe.jpg)<br>A cafe |
| ![The hospital's reception](docs/images/hospital-reception.jpg)<br>The hospital's reception | ![On the ward](docs/images/hospital-ward.jpg)<br>On the ward |
| ![A junction in the USA](docs/images/region-usa.jpg)<br>A junction in the USA | ![The same junction in the UK](docs/images/region-uk.jpg)<br>The same junction in the UK |
| ![Police, ambulance and fire, USA and UK](docs/images/region-vehicles.jpg)<br>Police, ambulance and fire, USA and UK | ![A shop with flats above](docs/images/rooms-shop.jpg)<br>A shop with flats above |
| ![Nobody looks the same](docs/images/people.jpg)<br>Nobody looks the same | ![Out with the pram](docs/images/pram.jpg)<br>Out with the pram |
| ![Faces close up](docs/images/people-faces.jpg)<br>Faces close up | ![Your living room](docs/images/home-living.jpg)<br>Your living room |
| ![Your own front door, and the stairs](docs/images/home-stairs.jpg)<br>Your own front door, and the stairs | ![A game on the television](docs/images/home-game.jpg)<br>A game on the television |
| ![The view from an office tower](docs/images/office-view.jpg)<br>The view from an office tower | ![In class](docs/images/school-class.jpg)<br>In class |
| ![Break time](docs/images/school-corridor.jpg)<br>Break time | ![The bathroom](docs/images/home-bathroom.jpg)<br>The bathroom |
| ![A newborn](docs/images/newborn.jpg)<br>A newborn | ![Stopping to talk](docs/images/chat.jpg)<br>Stopping to talk |
| ![Home from school](docs/images/home-from-school.jpg)<br>Home from school | ![Toddler to grandmother](docs/images/elders.jpg)<br>Toddler to grandmother |
| ![Uniforms, kits and sport](docs/images/uniforms.jpg)<br>Uniforms, kits and sport | ![Stopping at the market](docs/images/walking.jpg)<br>Stopping at the market |
| ![Waiting for the lights](docs/images/traffic-lights.jpg)<br>Waiting for the lights | ![The same junction at night](docs/images/lights-at-night.jpg)<br>The same junction at night |
| ![A family and its bills](docs/images/household.jpg)<br>A family and its bills | ![The cemetery](docs/images/graveyard.jpg)<br>The cemetery |
| ![While you were away](docs/images/while-away.jpg)<br>While you were away | |
| ![The Stone Age](docs/images/stone-age.jpg)<br>The Stone Age | ![The Middle Ages](docs/images/middle-ages.jpg)<br>The Middle Ages |
| ![The Machine Age](docs/images/machine-age.jpg)<br>The Machine Age | ![The Tech Age](docs/images/tech-age.jpg)<br>The Tech Age |
| ![The Space Age](docs/images/space-age.jpg)<br>The Space Age | ![Ages and what the next one needs](docs/images/ages.jpg)<br>Ages and what the next one needs |
| ![Landing on the Moon](docs/images/moon-landing.jpg)<br>Landing on the Moon | ![The Moon base](docs/images/moon-base.jpg)<br>The Moon base |
| ![No two towers alike](docs/images/skyline.jpg)<br>No two towers alike | ![The skyline at night](docs/images/skyline-night.jpg)<br>The skyline at night |
| ![More than one way to build things](docs/images/many-ways.jpg)<br>More than one way to build things | ![The Space Age town](docs/images/space-street.jpg)<br>The Space Age town |
| ![Making way for a fire engine](docs/images/pulling-over.jpg)<br>Making way for a fire engine | ![Cars left at the kerb](docs/images/parked-cars.jpg)<br>Room for cars at the kerb |
| ![Every vehicle](docs/images/vehicles.jpg)<br>Every vehicle | ![Cars left at the kerb](docs/images/parked-cars.jpg)<br>Cars left at the kerb |
| ![Mars](docs/images/mars.jpg)<br>Mars | ![A Stone Age village](docs/images/stone-street.jpg)<br>A Stone Age village |
| ![A stone circle](docs/images/stone-circle.jpg)<br>A stone circle | ![Cooking fires at dusk](docs/images/stone-fire.jpg)<br>Cooking fires at dusk |
| ![The painted cave](docs/images/painted-cave.jpg)<br>The painted cave | ![The castle](docs/images/castle.jpg)<br>The castle |
| ![A monastery](docs/images/monastery.jpg)<br>A monastery | ![Market day](docs/images/medieval-market.jpg)<br>Market day |
| ![A medieval town in the evening](docs/images/medieval-dusk.jpg)<br>A medieval town in the evening | ![Windmills by the sea](docs/images/windmills.jpg)<br>Windmills by the sea |
| ![What the Middle Ages can build](docs/images/medieval-menu.jpg)<br>What the Middle Ages can build | ![A coal power station](docs/images/steam-town.jpg)<br>A coal power station |
| ![Railway stations](docs/images/machine-station.jpg)<br>Railway stations | ![The Space Age skyline](docs/images/space-street.jpg)<br>The Space Age skyline |
| ![A fusion power station](docs/images/fusion.jpg)<br>A fusion power station | ![Dome homes](docs/images/dome-homes.jpg)<br>Dome homes |
| ![Choosing where to fly](docs/images/other-worlds.jpg)<br>Choosing where to fly | ![Coming down on the Moon](docs/images/moon-descent.jpg)<br>Coming down on the Moon |
| ![Driving the Moon rover](docs/images/moon-rover.jpg)<br>Driving the Moon rover | ![Walking on Mars](docs/images/mars-walk.jpg)<br>Walking on Mars |
| ![Walk around the city](docs/images/walking.jpg)<br>Walk around the city | ![Drive](docs/images/driving.jpg)<br>Drive |
| ![Fly a jet](docs/images/jet.jpg)<br>Fly a jet | ![Take a helicopter](docs/images/helicopter.jpg)<br>Take a helicopter |
| ![Take a penalty](docs/images/penalty.jpg)<br>Take a penalty | ![Shoot some hoops](docs/images/basketball.jpg)<br>Shoot some hoops |
| ![Work a night shift with the police](docs/images/police-shift.jpg)<br>Work a night shift with the police | ![Street life](docs/images/people-street.jpg)<br>Street life |
| ![A rocket launch](docs/images/launch.jpg)<br>A rocket launch | ![A booster landing](docs/images/booster.jpg)<br>A booster landing |
| ![A tornado](docs/images/tornado.jpg)<br>A tornado | ![A meteor strike](docs/images/meteor.jpg)<br>A meteor strike |
| ![Flooding](docs/images/flood.jpg)<br>Flooding | ![A lightning storm](docs/images/lightning.jpg)<br>A lightning storm |
| ![Match day](docs/images/match.jpg)<br>Match day | ![Ice hockey](docs/images/hockey.jpg)<br>Ice hockey |
| ![American football](docs/images/football.jpg)<br>American football | ![The race track](docs/images/racing.jpg)<br>The race track |
| ![The swimming pool](docs/images/pool.jpg)<br>The swimming pool | ![The golf course](docs/images/golf.jpg)<br>The golf course |
| ![The amusement park](docs/images/funfair.jpg)<br>The amusement park | ![After dark](docs/images/night.jpg)<br>After dark |
| ![The airport](docs/images/runway.jpg)<br>The airport | ![The air base](docs/images/air-base.jpg)<br>The air base |
| ![The railway](docs/images/railway.jpg)<br>The railway | ![A city street](docs/images/street.jpg)<br>A city street |
| ![A wheat field](docs/images/fields-wheat.jpg)<br>A wheat field | ![Sunflowers](docs/images/fields-sunflowers.jpg)<br>Sunflowers |
| ![Rows of lettuce](docs/images/fields-cabbage.jpg)<br>Rows of lettuce | ![A vineyard above the sea](docs/images/fields-vines.jpg)<br>A vineyard above the sea |
| ![A terrace](docs/images/terraces.jpg)<br>A terrace | ![A car dealership](docs/images/dealership.jpg)<br>A car dealership |
| ![Lorries, vans and buses](docs/images/lorries-vans-buses.jpg)<br>Lorries, vans and buses | ![Petrol, tuned and electric](docs/images/electric-and-petrol.jpg)<br>Petrol, tuned and electric cars |
| ![Charging points](docs/images/charging-points.jpg)<br>Charging points at a dealership | ![Choosing an electric car](docs/images/buy-electric.jpg)<br>Choosing an electric car |
| ![A factory](docs/images/factory.jpg)<br>A factory | ![A warehouse](docs/images/warehouse.jpg)<br>A warehouse |
| ![Tennis](docs/images/tennis.jpg)<br>Tennis | ![Streets that curve](docs/images/curving-streets.jpg)<br>Streets that curve |
| ![Cars you can see into](docs/images/see-through-cars.jpg)<br>Cars you can see into | ![Office glass](docs/images/office-glass.jpg)<br>Office glass, with the street reflected in it |
| ![Rain](docs/images/rain.jpg)<br>Rain | ![Snow](docs/images/snow.jpg)<br>Snow |
| ![A frozen lake](docs/images/frozen-lake.jpg)<br>A frozen lake | ![Weather and time of day](docs/images/weather-window.jpg)<br>Weather and time of day: press `T` |
| ![The arcade](docs/images/arcade.jpg)<br>The amusement arcade | ![Star Raid](docs/images/arcade-game.jpg)<br>One of its three machines you can play |
| ![The coaster park](docs/images/coaster-park.jpg)<br>The coaster park | |
| ![The golf course](docs/images/golf-course.jpg)<br>The golf course | ![The driving range](docs/images/driving-range.jpg)<br>The driving range |
| ![Woods above the sea](docs/images/woods.jpg)<br>Woods above the sea | ![Street trees](docs/images/street-trees.jpg)<br>Street trees |
| ![Farms and orchards](docs/images/farms.jpg)<br>Farms and orchards | ![Rain](docs/images/rain.jpg)<br>Rain |
| ![A wide avenue](docs/images/wide-avenue.jpg)<br>A wide avenue, with a turning lane down the middle | ![A tower going up](docs/images/tower-site.jpg)<br>A tower going up |
| ![Building a house](docs/images/house-site.jpg)<br>Building a house | [A clip of a terrace going up](docs/building-going-up.mp4) |
| ![A fire lane outside the fire station](docs/images/fire-lane.jpg)<br>A fire lane outside the fire station | ![Traffic lights on arms over the road](docs/images/american-junction.jpg)<br>Lights over the road |
| ![An all-way stop](docs/images/stop-signs.jpg)<br>An all-way stop | ![Driving the fire engine](docs/images/siren-drive.jpg)<br>Driving the fire engine, siren on |
| ![Water pipes](docs/images/water-pipes.jpg)<br>Water pipes | ![Sewers](docs/images/sewers.jpg)<br>Sewers |
| ![Power cables](docs/images/power.jpg)<br>Power cables | ![Fire cover](docs/images/fire-cover.jpg)<br>Fire cover |
| ![Disaster switches](docs/images/disasters.jpg)<br>Disaster switches | ![Junction control](docs/images/junction.jpg)<br>Junction control |
| ![People walking, running and talking as recorded from real people](docs/images/people-moving.jpg)<br>Movement recorded from real people<br>[A clip of it](docs/people-moving.mp4) | |
| ![The people of the city](docs/images/people-real.jpg)<br>The people of the city, made from photographs of real people | ![At the gym](docs/images/inside-gym.jpg)<br>At the gym |
| ![Faces: skin with pores, freckles and stubble](docs/images/people-expressions.jpg)<br>Faces: skin with pores, freckles and stubble | ![Bodies that bend at the joints](docs/images/people-joints.jpg)<br>Bodies that bend at the joints<br>[A clip of faces moving](docs/people-faces.mp4) |
| ![Inside the bank](docs/images/inside-bank.jpg)<br>Inside the bank | ![A cash machine outside the bank](docs/images/cash-machine.jpg)<br>A cash machine outside the bank |
| ![Airport check-in](docs/images/inside-airport.jpg)<br>Airport check-in | ![On the plane](docs/images/plane-ride.jpg)<br>On the plane |
| ![In the railway station](docs/images/inside-station.jpg)<br>In the railway station | ![On the train](docs/images/train-ride.jpg)<br>On the train |
| ![Hiring shoes](docs/images/bowling-desk.jpg)<br>The bowling alley's desk | ![At the gym](docs/images/inside-gym.jpg)<br>At the gym |
| ![In church](docs/images/inside-church.jpg)<br>In church | ![On the factory floor](docs/images/inside-factory.jpg)<br>On the factory floor |
| ![What somebody is thinking](docs/images/sim-mind.jpg)<br>What somebody is thinking | ![A family at home](docs/images/family.jpg)<br>A family at home |

### People close up

People near you blink, look about, talk with moving lips, and smile or scowl
depending on how their day is going. Walk up to somebody and they will usually
notice: the eyes go first, then the head turns.

The way they move is recorded from real people, in the free motion capture
library at Carnegie Mellon University (mocap.cs.cmu.edu). There are thirty walks,
four runs, and people standing about and talking with their hands. Everyone has a
walk of their own, and older people and pregnant women have theirs.

### Homes, flats, offices and schools

**Homes.** Walk up to a house or a block of flats and press E. The first one you
go into becomes yours. There is a bathroom, a bedroom, a wardrobe, a kitchen, a
television with four channels and a game to play on it, and a telephone to ask
somebody round. Spend time together and you can fall in love and move in.

**Flats and offices** have a lobby, a lift to every floor and stairs. Town halls,
libraries, universities, police and fire stations open the same way.

**Schools** have a bell, lessons, break and dinner time. Join a class at the
office, take an empty desk and answer the teacher's three questions to pass.

**Banks and cash machines.** Open an account and your wages are paid in and earn
interest. Take out or pay in at any cash machine: outside banks, some shops,
stations, the airport, hospitals and universities. Banks also lend, and a quarter
of your wages goes to paying it back.

**Airport and stations.** Buy a ticket, go through security, wait at the gate and
fly, looking out of the window. Or say you're the pilot and fly it yourself. At
the station, buy a ticket and catch the next train from the platform.

**Ten-pin bowling.** Hire shoes at the desk, walk to lane 3 and press E. A and D
step across, the mouse (or Shift with A and D) aims, hold Space and let go to
bowl, and A and D curl the ball while it rolls. Ten frames, scored properly.

**Golf and mini golf.** Hold Space to swing back, let go to swing through. The
mini golf has nine holes, with a windmill, a castle, a volcano and a lighthouse
in the way. Hold Shift with A and D to aim finely, and stay out of the water.

**At the pictures.** Four short films to choose from at the cinema or the
multiplex: buy a ticket, find a seat and watch. The drive-in is on the edge of town.

**Cinema, gym, church and factory.** Watch a film, use the treadmill or weights,
light a candle or get married, and work a shift on the line.


## Building it

The only third-party dependency is SDL2, and CMake fetches and builds it
automatically if you don't already have it. So a fresh clone needs nothing but
CMake 3.16+ and a C++17 compiler.

### Windows (Visual Studio 2022)

```
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Then open `build/Cityscape.sln` and press F5. `cityscape` is already set as
the startup project, the debugger working directory is the repo root, and the
SDL2 DLL is copied next to the executable, so it runs straight from the IDE.

### macOS

```
cmake -B build -G Xcode
cmake --build build --config Release
```

Or with plain Makefiles:

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

macOS has no OpenGL ES and caps out at OpenGL 4.1, which is why the renderer
targets **OpenGL 3.3 Core** — the highest version all three platforms share.
Apple has deprecated OpenGL but it still works; a Metal backend would slot in
behind the same platform interface if that ever changes.

### Linux

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/bin/cityscape
```

You may need the usual SDL2 build dependencies (`libx11-dev`, `libxext-dev`,
`libasound2-dev` or equivalent) for the bundled SDL2 to configure.

## Playing it

| Key | Action |
| --- | --- |
| `W` `A` `S` `D` or arrows | Pan the camera |
| `Q` `E` | Rotate |
| Mouse wheel | Zoom |
| Right-drag | Orbit |
| `F10` | Record what you are doing; again to stop |
| `F12` | Screenshot (written beside the executable) |
| `1`–`9`, `0`, `-`, `=` | Open a toolbox: zones, roads, buildings and so on |
| `B` | Bulldoze |
| `N` | Districts: paint part of the city and give it its own rules and tax |
| `L` | Bus lines: draw your own, stop by stop |
| `F` | Walk around the city yourself |
| `G` | The ages, and flights to other worlds |
| `X` | Natural disasters: start one, switch each kind on or off, choose how often they happen, rebuild afterwards |
| `P` | Photo mode: time of day, sky, lens and soft focus |
| Click a person, car or bike | Meet them, or ride along with them |
| `V` | Layers: pipes, sewers and cables under the streets, and maps of each service |
| `Ctrl`+`S` | Save the city |
| `[` `]` | Previous or next item in the open toolbox |
| `Space`, `,` `.` | Pause, slower, faster |
| `Tab`, `Shift`+`Tab`, `Enter` | Move around the menus without a mouse |
| `Ctrl` with `+` or `-` | Menu and text size, 75% to 250% |
| `Esc` | Put the tool down or close a window. Quit is in the menu |

Click the money panel for the budget: taxes, department funding and loans.
With no tool in hand, click a building to see its staff, services and trade.
High contrast and colour-blind friendly themes are in the menu at the right of
the toolbar.

The clock runs through a full day and night, with an hour passing every 7.5
seconds at normal speed. The speeds are pause, 1x, 3x and 10x.

- **Layers** (`V`) fades the town to show water pipes, sewers or power cables.
  Grey pipes are dry, and a building in red has no connection. The other layers
  colour the ground by police, fire, health, schools, parks, land value,
  pollution or traffic.
- **Ratings.** People rate the city out of five and say what is wrong. Click the
  face in the bottom bar.
- **Districts** (`N`) can have cycle lanes, a lorry ban, recycling, smoke alarms,
  a neighbourhood watch, a height limit or an energy scheme, and their own tax.
- **Bus lines** (`L`). Pick Draw a new line and click streets in turn. Click the
  first stop again to finish.
- **Wide avenues.** Two lanes each way and a turning lane down the middle, three
  squares across. Drivers pick a lane for where they are going, overtake, and
  wait in the middle to turn left. Narrower streets join them by themselves.
- **Buildings go up.** Builders clear the ground, pour the foundations and raise
  the walls inside scaffolding, by day only. Nobody moves in until it is done.
  Click a site to see how far along it is and how many builders it has.
- **Junctions.** Click one with no tool in hand to make it traffic lights, a
  roundabout or stop signs, and to change how long the lights stay green.
- **Disasters** (`X`): tornado, earthquake, flood, meteor, lightning and wildfire. Each has its own on and off switch.
  A storm shelter gives more warning and keeps people safer. One button rebuilds
  what was lost at half price. Set them to Never if you would rather not.
- **Mods.** Add your own buildings with a text file. See [mods/README.md](mods/README.md).
- **Move a building** is in the Bulldoze toolbox. It costs a tenth of the price.
- **People** have a home, a family and usually a job. They get hungry, tired,
  bored and lonely, and decide where to go next from that, the time, the weather,
  how far it is and whether they liked it last time. Click one to see what they
  are doing and thinking, or to follow them.
- **USA or UK.** Choose when you start a city, or change it later in the main menu
  under Settings. It sets the side of the road people drive on, the road
  markings, signs, traffic lights and roundabouts, and the look of police cars,
  ambulances, fire engines, buses, taxis and number plates.
- **Walk into the shops.** Step into the city on foot and press E at a shop door.
  There are grocers, clothes shops, bookshops and cafes. Take things off the
  shelves, pay at the till, sit down with a coffee, or talk to the customers, who
  live in your city. New clothes change how you look, and a textbook means better
  pay. B puts everything back and Esc leaves. A shop with no power or staff is shut.
- **Walk into the hospital.** Hospitals and clinics have a reception, a waiting
  room, a doctor's room and a ward. Check in, wait to be called and sit down with
  the doctor to get your health back: free in the UK, for a fee in the USA. Visit
  the patients, or ask at the desk for a shift, an ambulance or the helicopter.
- **Rooms behind the glass.** Offices have desks, screens and people at work in
  the daytime, homes have living rooms, shops have shelves and customers, schools
  have classes with a teacher, and hospitals have wards with patients and nurses.
  Lamps and sunlight cast shadows in there. A place with no power or staff is
  dark and empty. The Low graphics setting leaves the shadows out.
- **Match days.** Football, American football, baseball and ice hockey are played
  every day with live scores. Click the ground to set the ticket price. The rink
  is open for skating before the evening match.
- **The amusement park** has a rollercoaster, a big wheel and five more rides.
  Click it to set the price, or to take a seat yourself.
- **Concerts** happen every evening at the bandstand and the arena.
- **The space centre** launches a satellite every three days and lands the
  booster. Each satellite earns money. Launch one yourself from its window.
- **Bases.** People can join the army, air force or navy from 18.
- **Railways** are in the Transport toolbox. Drag track past a station on each
  side; a train starts by itself, and barriers close where track crosses a road.
- **Buses.** The number of school and city buses is set in the Schools and
  Transport toolboxes.

### The ages

Start a new city in any of five ages, and take it through the rest. Press `G` to see how near the next one is.

| Age | What it is like | To leave it |
|---|---|---|
| Stone Age | Huts, dirt tracks, people in hides, no power or pipes | 90 people, 30 knowledge, a stone circle |
| Middle Ages | Timber houses, cobbles, horse carts, castles, windmills | 220 people, 180 knowledge, a castle |
| Machine Age | Brick, coal, water mains, railways, the first cars | 600 people, 600 knowledge, a railway station |
| Tech Age | Towers, airports, hospitals, stadiums | 1,200 people, 1,500 knowledge, a university |
| Space Age | Sky gardens, fusion power, hover cars, rockets | |

People gather knowledge, and places to learn speed it up: a painted cave, a monastery, then schools. When a new age begins, the roads and traffic change at once and old houses are replaced a few at a time. From the Machine Age on, that needs power and water, so build those first. Cities saved before there were ages open in the Space Age with everything unlocked.

### The Moon and Mars

With a space centre in the Space Age, press `G` and fly to the Moon. Land there once and Mars opens up.

| Key | |
|---|---|
| Coming down | `Space` fires the engine, `W` `A` `S` `D` steer, `R` lets the pilot land her |
| On foot | `W` `A` `S` `D` and the mouse, `Space` leaps, `E` climbs on the rover or flies home |
| `F` | Plant the city's flag |
| `B` | Build the next base module, for $1,500. The base is there again next time |

Five rock samples are lying about on each trip, worth $600 each.

### Down in the city

Press `F`, or click somebody and choose *Be them*. `Esc` makes you the mayor again.

| Key | |
|---|---|
| `W` `A` `S` `D`, mouse | Walk and look. `Shift` runs, `Space` jumps, `V` swaps between over the shoulder and through your own eyes |
| `E` | Go into the building beside you, get in or out of something, or borrow a passing car |
| `C` | Have a car brought to you |
| `1` to `6` | Pick from the list when you are indoors |
| In a car | `W` `S` to drive, `A` `D` to steer, `Space` for the horn and brake |
| In a fire engine, police car or ambulance | The same, and `Q` for the siren. Traffic pulls over and the lights turn green. Go into a fire, police or medical building to take one out, then follow the arrow to a call and stop outside |
| In a plane | `W` `S` throttle, `A` `D` turn, `Space` or the mouse to pull up, `Shift` to push down |
| In a helicopter | `Space` up, `Shift` down, `W` `A` `S` `D` to fly |
| In sport | Aim with the mouse or `A` `D`, hold `Space` for power, let go |

- **Fly**: light aircraft and airliners from an airport, jets from an air base, helicopters from helipads, hospitals and police stations. Land gently, or you wake up in hospital.
- **Work** at any building with jobs. Police, paramedics, firefighters, bus and delivery drivers go out on a round; other jobs are a test of timing. Classes at a school or library raise your pay.
- **Play**: penalties, ice hockey, basketball, field goals, baseball, golf and tennis. Or buy a ticket and watch a match.
- Doctors, food, new clothes and a night's sleep are all where you would expect them.

### Families

Click any home and choose *Their life and money*, or click somebody in the street and choose *Their family*.

- **Growing up**: everybody ages a year for each year on the calendar, which is twelve of the days you watch, and nobody lives past 110. A pregnancy lasts nine months. Children start primary school at five and high school at eleven, and those with the grades go on to university. At 23 they leave home, and many get a first home of their own in your city.
- **Taking after their parents**: everyone is male or female, and children inherit their skin, hair and eye colour, and how quick they are, half from each parent.
- **Money**: wages and pensions come in once a month and the bills go out: rent, electricity, gas, water, phone, food and school things. Heating costs more in winter. After three months unpaid, the electricity, gas or phone is cut off.
- **Getting by**: when something happens, each family weighs it up in its own way. Short of money, they might work overtime, cut back, borrow from family or put a bill off. They look for work, retrain, turn down a promotion to be at home, mend the boiler themselves, help with homework or put off having a baby until they can afford it.
- **What you can do**: follow a family's news, pay what they owe, suggest a baby, or change which school the children go to.
- **Graveyards**: people die, mostly of old age, and each is buried under a stone of their own, with a funeral the next morning. Build a burial mound, graveyard, cemetery or crematorium before you run out of room.

### Leaving it running

The city can carry on while you do something else. In *Settings, In the background*, choose what happens when you switch to another window or minimise the game:

- **Pause**: the city waits for you.
- **Carry on**: at whatever speed you left it. This is the default.
- **Years go by**: about a year every 40 seconds.

Minimised, it draws nothing and stays quiet, and it still saves itself every few minutes. When you come back it tells you who was born, married and died, and how the money went. To skip ahead while you watch, choose *Let time pass* in the menu, for 1, 5, 10 or 25 years. The game has to be open: nothing happens while it is closed.

## Graphics cards

Settings, then Graphics, lists the graphics cards in the computer, shows which one the game is running on
and lets you ask for another from the next start. Quality is chosen to suit the card, and lowered if the
game runs slowly. You can fix it yourself instead.

| Quality | Chosen for | What it adds |
| --- | --- | --- |
| Low | Older built-in graphics | Smaller shadows, detail kept closer in |
| Medium | GTX 900 and 10 series, RX 400 and 500, laptops | Shadows, reflections in water |
| High | RTX 20, GTX 16, RTX 3050, RX 5000, Arc A3 to A5 | Soft shadows, shaded corners and creases, glow, blades of grass, 4 times smoothing |
| Ultra | RTX 3060 and up, RX 6600 and up, Arc A7 and B series | All of it at twice the size and much further off, 8 times smoothing |

It is all ordinary drawing through OpenGL 3.3, not ray tracing. On Windows, asking for another card uses the
system's own setting for this program (System, Display, Graphics), which tells built-in graphics from a
separate card. On Linux it uses render offload, and macOS shares out the cards itself.

Everything that moves is worked out on all the processor's cores, and only what the camera can see. Build
the Release version to play: Debug is many times slower.

## Filming

**While you play:** press `F10` to start recording and `F10` again to stop. It takes thirty pictures a second
with the sound, and puts the film in a `films` folder beside your saved cities.

**The trailer:** open the `trailer` folder beside the game and double-click `Film the trailer.bat`, or run
`film-the-trailer.sh` on Mac and Linux. It films all 23 shots at 1920 by 1080, adds the titles and the music,
and saves `Cityscape trailer.avi` beside the game. It needs about 4 GB of free disk while it works.

| Flag | Meaning |
| --- | --- |
| `--trailer` | Film the trailer |
| `--film-rate 60` | Sixty pictures a second instead of thirty |
| `--width N` `--height N` | Another size, such as 3840 by 2160 |
| `--quality ultra` | Instead of whatever suits the card |
| `--trailer-shots N`, `--trailer-to PATH` | Only the first N shots; where to save it |

Films are `.avi`, with nothing to install. If [ffmpeg](https://ffmpeg.org) is installed you get a much smaller
`.mp4` as well. The shots are listed in `trailer/shots.txt`, one to a line, so you can change them.

## Command line

Useful while developing, and for reproducing a particular view.

| Flag | Meaning |
| --- | --- |
| `--seed N` | Map seed |
| `--map N` | Map size, N×N tiles |
| `--town` | Generate a demo city on the map |
| `--width N` `--height N` | Window size |
| `--dist` `--yaw` `--pitch` | Camera framing |
| `--focus X Z` | Camera focus tile |
| `--focus-on ID` | Camera on a kind of building, such as `stadium` |
| `--scenery F` | Scenery density, 0 to 1 |
| `--layers MASK` | Draw only some layers: 1 ground, 2 roads, 4 buildings, 8 scenery, 16 water |
| `--showcase NAME` | Render one catalogue: `trees`, `buildings`, `rocks`, `flowers`, `people`, `vehicles`, `audit` |
| `--showcase vehicle:0,7,16` | The vehicles with those numbers close up, front and back |
| `--settle 240 --calls 12` | Runs the streets for 240 seconds with a call for help every 12, and reports how the crews got through |
| `--showcase ways:church` | Every way of building one thing, side by side |
| `--warmup N`, `--simtest N` | Run N days before drawing, or run N days and print a report |
| `--ui NAME` | Open `budget`, `settings`, `shop` or a toolbox key |
| `--text-size N`, `--high-contrast`, `--colour-safe` | Accessibility settings |
| `--new`, `--starter`, `--load PATH` | Start an empty city, a small one, or a saved one |
| `--menu` | Start at the title screen, which is also what no flags does |
| `--time H` | Hour of the day, 0 to 24 |
| `--layer N` | Open a layer: 1 water, 2 sewers, 3 power, 4 to 12 the maps |
| `--look-at WHO D T` | Face somebody from D away, T degrees round: `baby`, `pram`, `expecting`, `elder`, `pupil`, `talk`, `woman`, `man`, or `lights` for the nearest traffic lights |
| `--quality LEVEL` | `low`, `medium`, `high`, `ultra` or `auto`, whatever Settings says |
| `--sharpness N` | Draw at N percent of the window size, 50 to 200 |
| `--gpus` | List the graphics cards and what each suits, then exit |
| `--plain-people` | Use the simple bodies drawn in code instead of `people/people.bin` |
| `--lifetest YEARS` | Run everybody's family life for that many years and print a report |
| `--pass YEARS`, `--away S`, `--background N` | Skip ahead; or act as if in another window for S seconds, in mode 0, 1 or 2 |
| `--settle S` | Let the streets run for S seconds before a screenshot |
| `--incident NAME` | Set off a `fire`, `crime` or `medical` call |
| `--age N` | The age to start in, 0 for the Stone Age to 4 for the Space Age |
| `--play shop --shop 0` | Starts inside a shop: 0 a grocer, 1 clothes, 2 books, 3 a cafe |
| `--shop-test` | With `--play shop`: runs ten minutes in every kind of shop and reports how customers got on |
| `--region uk` | Streets and vehicles from the UK, or `usa` |
| `--stand ID X Z TURN` | Puts one building on that square of the demo city, for pictures |
| `--play moon`, `--play mars` | Go straight there. Add `--play-near land`, `walk`, `base` or `rover` |
| `--site ID AMOUNT` | Put the nearest building of that kind back to being built, 0 to 1 of the way through |
| `--play WHAT` | Begin in the street: `walk`, `car`, `fire`, `police`, `ambulance`, `heli`, `light`, `airliner`, `jet`, `work`, `penalties`, `ice`, `hoops`, `fieldgoals`, `batting`, `golf` or `rally` |
| `--play-near ID`, `--play-keys T KEYS` | Start at a building; hold these keys from T seconds, such as `w,shift` |
| `--disasters-only N` | Allow only one kind of disaster, 0 to 5 |
| `--disaster NAME`, `--disaster-time S` | Begin with a `tornado`, `earthquake`, `flood`, `meteor`, `lightning` or `wildfire`, S seconds in |
| `--shot PATH` | Write a PNG and exit |
| `--film PATH`, `--film-seconds N` | Record raw video (`PATH.rgb`) and sound (`PATH.f32`) for ffmpeg |
| `--film-shot T X Z DIST PITCH YAW HEIGHT` | A camera position at time T. Repeat to move between them |
| `--film-follow bus`, `--film-ride 0` | Film from a bus, car, bike or person, or from a ride |
| `--record S` | Record S seconds of play, then exit |
| `--pace` | Print how long the game takes a frame, part by part |
| `--fullscreen`, `--no-vsync` | As they sound |

## Scale

One square of the map is 8.6 metres. A street fills a square: two lanes of 3.2 metres and a pavement either
side. People, vehicles, street furniture and buildings are all stood down to that from the size they are drawn
at, in `cpp/src/math/scale.h` and `standing()` in `cpp/src/mesh/building_mesh.cpp`.

Vehicles are modelled in metres, bumper to bumper (`cpp/src/mesh/vehicle_mesh.cpp`), on bodies worked out from a
side view, a plan and a cross-section (`cpp/src/mesh/bodywork.cpp`). A street has room for cars down one side, so
traffic moves over to pass them. Trees stand along the pavements of streets and avenues.

## How it is laid out

```
cpp/src/
  platform/   window, input, audio, GL loader; SDL2 and offscreen backends
  math/       vectors, matrices, deterministic RNG, gradient noise
  render/     mesh builder, shaders, materials, camera
  world/      the tile grid, map generation, chunked terrain meshing
  mesh/       mesh factories: nature, buildings, vehicles; people (`humans.cpp` shapes, dresses and poses the bodies in `people/`)
  buildings/  the catalogue, roads, zoning, placement
  sim/        economy, population, utilities, services
  agents/     pathfinding, citizens, traffic
  ui/         text, widgets, HUD, menus
  save/       binary save format
  film/       recording: the video writer and the trailer
  tools/      showcase scenes, demo town, render tests
unity/        the earlier Unity/C# version, kept for reference
```

### Why there are two renderers

`platform/platform_sdl.cpp` is the shipping backend. `platform_headless.cpp`
creates an offscreen OpenGL context through EGL with no display attached, so
the game can be rendered and screenshotted on a build machine with no GPU:

```
cmake -B build-headless -DCITYSCAPE_HEADLESS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-headless -j
EGL_PLATFORM=surfaceless ./build-headless/bin/cityscape --town --shot city.png
```

Nothing above the platform layer knows which backend it is running on, so what
the render test draws is exactly what the game draws. Several real bugs —
inverted winding, misplaced window panels, blown-out lighting — were found
this way and would otherwise have shipped.

## Licence

MIT. See [LICENSE](LICENSE).

Interface text is set in Inter, used under the SIL Open Font License 1.1.

The people come from MakeHuman's core assets, released under CC0 (public domain). See [`people/LICENCE.md`](people/LICENCE.md).
