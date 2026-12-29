# Port Calder

**An open-world driving game set in real Bangladeshi streets, written in C++ with GLUT and OpenGL.**

![The Fielder driving under the long flyover in Chattogram](docs/chattogram.jpg)

You are Sakib, a courier with a Toyota Corolla Fielder. Drive through Dhaka, Chattogram and Sylhet, or play the first story in the invented harbor city of Port Calder. Take jobs, dodge rickshaws and buses, borrow other cars and motorbikes, fly a Dreamliner from Hazrat Shahjalal International Airport and lose the police.

[Play it on Windows](#play-it-on-windows) · [Build it in Code::Blocks](#build-it-in-codeblocks) · [Play online with friends](#play-online-with-friends) · [Controls](#controls) · [Cars](#cars) · [Maps](#maps)

## Pictures

![Boeing planes at the gates of Terminal 3](docs/terminal3.jpg)

Terminal 3 of Hazrat Shahjalal International Airport

| | |
| --- | --- |
| ![A Boeing 787-8 Dreamliner on the apron](docs/dreamliner.jpg) The Boeing 787-8 Dreamliner, one of the two planes you can fly | ![A Boeing 777-300ER on the apron](docs/boeing-777.jpg) The Boeing 777-300ER, the other one |
| ![Terminal 1 at night with red letters on the roof](docs/terminal1-night.jpg) Terminal 1 at night | ![The glass control tower beside a white office block](docs/control-tower.jpg) The control tower |
| ![A pointed concrete arch over a canal beside 300 Feet Road](docs/canal-bridge.jpg) A canal bridge on 300 Feet Road | ![300 Feet Road with its white lamps, red walkway and canal](docs/300-feet.jpg) 300 Feet Road |
| ![Inside an underpass of 300 Feet Road](docs/underpass.jpg) An underpass on 300 Feet Road | ![The cockpit of the plane during take-off](docs/plane-cockpit.jpg) In the cockpit |
| ![Rows of parked cars on the decks of a car park](docs/car-park.jpg) The car park of Terminal 3 | ![The map with the runway marked in purple and a landing button](docs/landing-map.jpg) Picking the runway on the map to land |
| ![The Fielder driving up a ramp between two decks of the car park](docs/car-park-ramp.jpg) Driving up to the top deck | ![Sakib climbing the front of a brick house](docs/climbing.jpg) Climbing a house |

![Sakib leaning a Yamaha R15 into a bend](docs/bike-lean.jpg)

![A Bajaj Pulsar 150 and a Yamaha R15 with riders in helmets](docs/bikes.jpg)

The motorbikes: Bajaj Pulsar 150 and Yamaha R15

![The Padma Bridge crossing the river on its piers](docs/padma-bridge.jpg)

The Padma Bridge

| | |
| --- | --- |
| ![Buses on the Padma Bridge in the evening](docs/padma-bridge-evening.jpg) On the Padma Bridge in the evening | ![The Dhaka-Mawa Expressway beside the railway viaduct](docs/expressway.jpg) The Dhaka-Mawa Expressway |
| ![Bosila Mor, where Bosila Road meets the Beribadh](docs/bosila-mor.jpg) Bosila Mor on the Beribadh | ![Bosila Bridge over the river](docs/bosila-bridge.jpg) Bosila Bridge |
| ![Mohammadpur bus stand](docs/mohammadpur.jpg) Mohammadpur bus stand | ![The Parliament building behind its brick plaza](docs/parliament.jpg) The Parliament |
| ![Traffic near Kuril in the morning](docs/kuril-day.jpg) Kuril, Dhaka, by day | ![Shop signs lit up in Dhanmondi](docs/dhanmondi-evening.jpg) Dhanmondi, Dhaka, in the evening |
| ![Street lamps near Kuril at night](docs/kuril-night.jpg) Kuril, Dhaka, at night | ![A street corner in Sylhet](docs/sylhet.jpg) Sylhet |

![Neon signs reflected in the road in Port Calder](docs/port-calder.jpg)

Port Calder, the invented city

![The big map with a purple GPS route to a pin](docs/map-gps.jpg)

The map with the GPS locked on a place

![The view from the driver's seat, with the dashboard, the mirror and the street ahead](docs/first-person.jpg)

First person from the driver's seat

## What is in it

- One joined map, 33.4 by 53.5 km, from the airport, 300 Feet Road and Purbachal in the north through Dhaka and Keraniganj, down the expressway to Mawa and over the Padma Bridge to Jajira
- Two ways to the bridge: over Bosila Bridge and through Keraniganj, or from Dhanmondi by New Market, Dhaka University and Gulistan
- Maps of Kuril, Chattogram and Sylhet, and one invented city
- Hazrat Shahjalal International Airport with all three terminals, and Boeing 787, 777-300ER and 737 planes that land, taxi, park and take off
- Two planes you can fly yourself, a Boeing 787-8 and a 777-300ER, with a working cockpit, reverse, and a guided landing that you start on the map
- A car park at Terminal 3 with ramps to three decks, where you can park, or take one of the parked cars
- Walls, fences and houses that you can climb, up to the roof
- 300 Feet Road from Kuril to Kanchan Bridge, with its canals, underpasses, footbridges and bridges
- Two motorbikes to ride, a Bajaj Pulsar 150 and a Yamaha R15
- A list of 62 places to go to at once (press J)
- 15 detailed car models, plus CNGs, cycle rickshaws and city buses
- First person and third person cameras, on foot and in every vehicle
- Car interiors with working dials, a rear-view mirror, a screen that shows the GPS, and wipers
- A map that zooms from the whole region down to single buildings, and a GPS that shows the way and says the next turn
- Online play for up to 8 friends, with eight missions: a street race, gunmen in waves, a heist, a manhunt and more
- Five story jobs on each map, then endless timed deliveries
- Traffic, traffic lights, pedestrians and police who chase you
- Day and night, road reflections, glowing signs and real-time shadows
- Engine sounds and radio stations made by the code while you play

## Play it on Windows

1. Press **Code**, then **Download ZIP** at the top of this page, and unzip it.
2. Open `bin/Win64` and run `PortCalder.exe`.

Keep all the folders together. The program needs `libfreeglut.dll` beside it, and it reads the streets from `maps` and the cars from `cars`.

## Play online with friends

![Two players in a street race through Dhanmondi](docs/online-race.jpg)

One of you hosts the game on their own PC and the others join it. Nothing has to be paid or rented. Up to 8 players share the same city, the same traffic and the same weather. Everybody needs the same version of the game, so download it again if it says that the versions differ.

### On the same Wi-Fi

1. Everybody starts the game and presses O, then types a name.
2. One player picks the map on the title screen first, presses O and chooses **Host a game on this PC**.
3. Windows asks the host whether the game may use the network. Allow it for private **and** public networks.
4. The others press O. The host's game appears in the list by itself. Click it.

### From different homes

1. Everybody installs [Radmin VPN](https://www.radmin-vpn.com), which is free. It makes your PCs behave as if they were on the same Wi-Fi.
2. One player creates a network in Radmin VPN and tells the others its name and password. The others join that network.
3. One player hosts as above.
4. The others press O and type the address that Radmin VPN shows for the host, which begins with 26. Then choose **Join the friend at this address**.

If joining fails, check that all of you are online in Radmin VPN, that the address is the host's, and that the host allowed `PortCalder.exe` in the Windows firewall (Windows Security, Firewall & network protection, Allow an app through firewall). The game uses port 27115, TCP and UDP. The host's game must stay open: when the host leaves, the online game ends.

### Online missions

![The list of online missions](docs/online-missions.jpg)

Press O while you are online. Anybody can start a mission for everybody.

| Mission | What you do | Players |
| --- | --- | --- |
| Midnight Grand Prix | A street race through the traffic, gate after gate | 1 or more, against each other |
| Gang War | Five waves of gunmen shoot at you, the later ones with better guns and cars | 1 or more, together |
| The Big Heist | Beat the guards, grab the money bags, then escape from the police and the gang to the buyer | 1 or more, together |
| Medicine Run | Escort a van full of medicine while gunmen attack it from fast cars | 1 or more, together |
| The Bus Must Not Stop | A bomb goes off if the bus drops below 20 km/h. One drives it, the others fetch tools and drive right beside it to cut the wires | 2 or more, together |
| Manhunt | One of you runs for four minutes, the others are the police and have to box them in | 2 or more, against each other |
| Hot Suitcase | Hold the suitcase for 60 seconds. Ram whoever has it to steal it | 2 or more, against each other |
| Shootout | Everybody against everybody, the first to 10 wins | 2 or more, against each other |

![Two players run down a street in Gang War, with gunmen as red dots on the map](docs/online-gang-war.jpg)

- In the missions you play together, a friend who goes down can be helped up: stand beside them and hold E. If nobody comes, they come back after a while and the team loses a life.
- Press F at a car that a friend drives to ride along. You can shoot the pistol and the submachine gun from there. F gets out again.
- Guns for a mission are lent to you. Your own guns and ammo come back afterwards, and you keep the money you won.
- Friends have a name over their head and a dot on the map. Outside the missions players cannot hurt each other.
- Press I to write to everybody.
- Pausing does not stop the game for the others. Slow motion does not work online, and only the host can change the time and the weather. The story jobs wait until you play alone again.

## Controls

| Key | Action |
| --- | --- |
| W A S D | Walk or drive. W accelerates, S brakes |
| Mouse or arrow keys | Look around |
| Left Shift | Sprint |
| Space | Jump, climb the wall in front of you, or handbrake in a car |
| Left Ctrl | Stealth mode on or off |
| Right mouse button | Aim, and lock on to the person or patrol car closest to the cross. Moving the mouse frees the aim |
| Left mouse button | Fire, hold it for the automatic guns |
| R | Reload |
| T | Take cover behind a wall or a car, and leave it again |
| Tab (hold) | Weapon wheel: mark a weapon with the mouse and let go. A short press takes the next one |
| 1 to 6, or mouse wheel | Choose a weapon |
| Caps Lock or X | Special ability: slow motion |
| O | Play online with friends. While you are online: the list of missions |
| I | Online: write to everybody |
| F | Enter or leave a car, a motorbike or a plane, also a car that a friend drives |
| E | Horn in a car. On foot: see the guns in a shop, or hold it to help up a friend |
| Q (hold) | Radio wheel in a car. A short press takes the next station |
| . and , | Next and last radio station |
| C (hold) | Look behind |
| H or K | Headlights on or off |
| M | Map of the area around you, press again for the whole map |
| On the map | Mouse wheel or + and - zoom, drag or the arrow keys move it. Double-click a place to lock the GPS on it, double-click the pin to remove it |
| J | List of places to go to: click one, or use the arrow keys and Enter |
| V | Camera: third person or first person. In a car: near, further away, then the driver's seat |
| U | Sound on or off |
| G | Graphics: classic, fast or full |
| Y | Skip ahead two hours |
| B | Weather: automatic, clear, cloudy, rain or fog. The pause screen has buttons for it too |
| F3 | Hide or show the frame rate and how busy the graphics chip is |
| L | 60 fps limit on or off |
| P or Esc | Pause |
| F11 | Full screen without borders, or a window |

### Flying

Press J and choose **Fly a plane yourself**. Walk up to the 787 or the 777 and press F.

| Key | Action |
| --- | --- |
| W, S | More or less power. On the ground S brakes, and backs the plane up when you keep holding it |
| A D, or left and right arrow | Steer on the ground, turn in the air |
| Down arrow | Nose up |
| Up arrow | Nose down |
| Space | Brakes |
| N | Landing gear up or down |
| Enter | Land at the airport. A second press takes you straight to the runway |
| V | Camera: behind the plane, further away, or in the cockpit |
| F | Leave the plane when it stands still |

Taxi to the runway, hold W, and pull the nose up with the down arrow at about 260 km/h. The line at the bottom of the screen says what to do next. To land, line up with the runway, keep the wings level and sink slowly. The wheels and flaps work by themselves. If you raise the landing gear with N, it stays up until you lower it again, and a warning shows when you come down without it. A hard landing or a building ends the flight.

The plane can also land by itself. While flying, open the map with M and double-click the runway, which is marked in purple, or press Enter. The plane flies to the airport, lines up, lands and stops on the runway. If the airport is far away, press Enter again to go straight to the last kilometres. Any flying key gives you the controls back.

## How it plays

- Walk into the amber beacon outside the courier office to start a job. There are five story jobs, then endless timed deliveries.
- Press V to change the camera. The game remembers one choice for walking and one for driving. In the driver's seat, move the mouse to look around the car.
- In cover, A and D move along it. The right mouse button rises over a low cover or leans out at the corner of a wall. The patrol cannot hit you from the other side while you stay down.
- In stealth mode Sakib walks low and quietly, and the patrol notices you only from close by. Sprinting ends it.
- Slow motion lasts 8 seconds. The yellow bar shows what is left. It fills by itself, and faster on a quick drive.
- Walk up to a wall and press Space to climb it. W and S go up and down, A and D sideways, Shift climbs faster, and Space lets go. At the top Sakib pulls himself onto the roof. A fall from high up hurts.
- The headlights come on by themselves after dark. H or K switches them on or off at any time.
- The way into the car park of Terminal 3 is at its west end, under the blue sign. The map shows it as "Car park entrance". Each ramp leads straight on to the next deck.
- Double-click anywhere on the map to lock the GPS there. The purple line shows the way, the box above the small map says the next turn, and leaving the route gives you a new one. The GPS switches off when you arrive. While it is on, it replaces the line to the current job, whose amber dot stays on the map.
- Taking occupied cars, hitting people and using weapons in public raise your heat. The police then chases you, and shoots back if you fire guns.
- Gun shops are the orange squares on the map. Walk up to the table and press E. They sell a pistol, a submachine gun, a shotgun, an assault rifle and a scoped rifle, and ammo for each. All of them are invented models. You start with enough money for the pistol.
- To lose the patrol, stay out of sight for a while, or stop under the respray garage canopy ($100, which also repairs the car).
- Progress and cash are saved after each job, separately for each map.

## Motorbikes and planes

The motorbikes stand at the roadside and ride in the traffic, like cars. They lean into the turns: the bike goes over first, and the lean turns it, so it runs calmly at speed and comes back upright by itself. A hard crash throws you off. Sakib and the other riders wear helmets.

The planes follow the published sizes of the Boeing 787-8, 787-9, 777-300ER and 737-800. One circuit runs all the time: a plane lands, taxis along the runway and takes off again. The other planes stand at the gates. The paint is made up in the style of the airlines that fly to Dhaka and carries no airline logos.

All motorbikes and planes were modeled in code for this game. Their names belong to the makers, who have no part in this project.

## Cars

![All the cars in the game: Prius, Camry, Corolla taxi, Supra, Hilux, Land Cruiser, Fortuner police car, Honda Fit, Civic, CR-V, X-Trail, Swift, Carry, BMW 3 Series and the Fielder](docs/cars.jpg)

### The Fielder

The car you start with is a silver Toyota Corolla Fielder.

![The Fielder model from the front and back, and the same car in the game](docs/fielder.jpg)

### All cars

Toyota Corolla Fielder, Prius, Camry, Corolla, Supra, Hilux, Land Cruiser and Fortuner, Honda Fit, Civic and CR-V, Nissan X-Trail, Suzuki Swift and Carry, BMW 3 Series, plus CNGs, rickshaws and buses. The Fielder was modeled from photos for this game. The other cars are models that their authors share under CC BY 4.0, listed in [cars/CREDITS.md](cars/CREDITS.md). Keep that list with the game if you share it. The names belong to the car makers, who have no part in this project.

The game reads the models from the `cars` folder. If the folder is missing, it draws simpler cars instead.

## Maps

Pick a map on the title screen with the left and right arrow keys.

| Map | What is in it |
| --- | --- |
| Dhaka to the Padma Bridge | Hazrat Shahjalal International Airport, Airport Road, Kuril, 300 Feet Road, Purbachal and Kanchan Bridge, Banani and Mohakhali, Mohammadpur, Bosila Road and Bridge, the Beribadh with Dhaka Uddan and Chandrima Model Town, Gabtoli and the Savar road, Mirpur, Dhanmondi, New Market, Dhaka University and Gulistan, with the metro line. Then Keraniganj, the Dhaka-Mawa Expressway with its service roads and toll plazas, Mawa, the Padma Bridge and Jajira |
| Kuril and Bashundhara | Real streets, building outlines, the Kuril flyover and the expressways |
| Chattogram | GEC, Tiger Pass and Lalkhan Bazar with the long flyover. The ground is flat, without the real hills |
| Sylhet | Zindabazar and Ambarkhana, with the Surma river and its bridges |
| Port Calder | The original invented city |

Street names, street shapes and building outlines are real. In the joined Dhaka map most building heights come from satellite measurements too, and the widths of streets are worked out from the space between the buildings. The heights of bridges and embankments, the plants on the dividers and all facades are estimates. The Parliament, Shaheed Minar and the Rayer Bazar memorial are simplified models. Large name boards carry real names from the map data. Shop signs, characters and stories are invented, and the facades are generated, so ordinary buildings do not look like the real ones.

At the airport, the runway, taxiways, gates and outlines of the terminals come from the map data. The look of the terminals and the control tower follows photos on Wikimedia Commons: the mushroom columns and red letters of Terminals 1 and 2, the glass tower beside its office block, and the white roof with square skylights of Terminal 3. Heights, the back of the buildings, the hangars and the apron of Terminal 3 are estimates. The raised driveway in front of Terminals 1 and 2 lies at ground level in the game.

300 Feet Road is officially called July 36 Expressway, or Purbachal Expressway before that. Its lanes, service roads, footpaths and canals come from the map data too. The pointed arches over the canals, the white lamps, the red walkways and the striped barriers follow photos. The depth of the underpasses and the height of the bridges are estimates.

The Padma Bridge follows its published measurements: 6.15 km, 41 spans of 150 m on 42 piers, a 22 m wide road deck with four lanes, and one railway track below it inside the steel truss. The exact truss members, the shape of the pier heads, the height of the road above the ground, the slopes of the approaches, the fields and the village trees are estimates. Outside the city only the main roads and the roads around them are included, so the ground beyond them is open country.

Map data: (c) OpenStreetMap contributors and Overture Maps Foundation, under the Open Database License (ODbL). `tools/make_city.py` and, for the joined Dhaka map, `tools/make_dhaka.py` with `tools/north.py` turn that data into the files in `maps/`. Building heights in the Dhaka map: Google Open Buildings 2.5D Temporal dataset, CC BY 4.0. To add a city, make a `.city` file and add a line to `maps/cities.txt`.

The program looks for the `maps` folder beside itself and up to three folders up. Without it, only Port Calder can be played.

## Graphics

The game starts with classic graphics, which run on any PC. Press G for fast, and again for full, the look in the pictures above. Those two need OpenGL 3.3, which almost every PC from the last ten years has. If the computer can't keep up, the game drops to a lighter mode by itself. To start in full graphics, run `PortCalder.exe --full`.

There is no frame rate limit, so the game uses as much of the graphics chip as it can get. Press L for a 60 fps limit, which keeps a laptop cooler and quieter. The game remembers it. F3 hides or shows the frame rate at the bottom. The game starts in borderless full screen, F11 switches to a window, and that choice and the weather are remembered too.

On screens with Windows display scaling, text is drawn at the full resolution. The 3D picture in fast and full gets sharper by itself as long as the graphics chip has room to spare at 60 fps.

- Procedural instancing: every building is built from copies of one cube, including sills, balconies and air conditioners
- PBR materials: brick, plaster, concrete, rusty steel and car paint, all generated by the code
- Planar reflections on the roads, bloom on signs, windows and lamps, volumetric light, shadow mapping and color grading

## Build it in Code::Blocks

1. Open `PortCalder.cbp`.
2. Pick the `Win64` build target. Use `Win32` if your compiler is an older 32-bit MinGW.
3. Press F9 to build and run.

freeglut is already in the project, so there is nothing else to install. If you see "cannot find" or "incompatible" errors about freeglut, switch to the other target. If Windows can't run the build because `g++` is missing, install the Code::Blocks package whose name includes `mingw`.

## Build it elsewhere

- Linux: `sudo apt install g++ cmake freeglut3-dev`, then `cmake -S . -B build && cmake --build build && ./build/portcalder`
- Mac: install CMake and run the same `cmake` commands. GLUT comes with macOS. This has not been tested on a Mac.

## People

You play Sakib, in a black leather jacket. Everyone else has everyday clothes. Bodies walk and run with recorded human movement, take time to start, turn and stop, and fall for real when a car hits them. The models are from Microsoft's free Rocketbox library, see [people/CREDITS.md](people/CREDITS.md). Keep the `people` folder next to the game: without it, simple figures are drawn instead.

## Where things are

| File | What it holds |
| --- | --- |
| `src/main.cpp` | Window, input, camera, sky, lighting and drawing order |
| `src/world.cpp` | City layout, buildings, roads, props and collision |
| `src/city.cpp`, `src/cityview.cpp` | Loading and drawing the real maps, routes and traffic lights |
| `src/cars.cpp` | Car data, CNGs, rickshaws, buses, number plates and the simple stand-in cars |
| `src/carmodel.cpp` | Reads and draws the detailed car models |
| `src/carlamps.cpp` | Headlights, tail lights, brake lights, indicators and the light on the road |
| `src/gfx.cpp` | Textures, people and trees |
| `src/render.cpp`, `src/shaders.h` | Shader renderer, PBR textures, reflections, bloom, volumetric light, color grading |
| `src/sound.cpp` | All sounds and the radio, synthesized live |
| `src/game.cpp` | Driving physics, traffic, pedestrians, patrol and jobs |
| `src/people.cpp` | The bodies: walking, running, aiming, falling and getting up |
| `src/cockpit.cpp` | The insides of the cars: dashboard, dials, mirror, wheel, seats and wipers |
| `src/airport.cpp` | The airport: terminals, tower, hangars, gates, lights and the planes' timetable |
| `src/planes.cpp` | The models of the planes |
| `src/flight.cpp` | Flying a plane, and its cockpit |
| `src/bikes.cpp` | The motorbikes and how people sit on them |
| `src/guns.cpp` | The guns' data and models, and the gun shops |
| `src/gps.cpp` | The GPS: finding the way, following it and the next turn |
| `src/net.cpp` | The connection between the PCs of an online game |
| `src/online.cpp` | What the players see of each other: people, cars, planes, shots and messages |
| `src/coop.cpp` | The rules of the online missions |
| `src/hud.cpp` | Map, meters, text and menus |

Good first changes: car speed and grip in the `SPEC` table (`cars.cpp`), jobs in `writeMissions()` (`game.cpp`), and which district goes where in `zoneOf()` (`world.cpp`).

`portcalder --bot --city dhaka` plays the story jobs by itself without drawing and prints the result. It resets the save file for that map. `portcalder --netbot --host --mission 2 --players 2` and `portcalder --netbot --join 127.0.0.1` do the same for an online mission.

freeglut is included under its own license, in `freeglut/COPYING.txt`.
