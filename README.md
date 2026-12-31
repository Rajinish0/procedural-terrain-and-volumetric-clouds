![The yellow seaplane above a village with a lighthouse, a steam train passes behind the houses](docs/screenshot.png)

A hobby project now with claude on the driving seat, no longer requires an NVIDIA GPU.

The same place in the morning, at noon, at sunset and at night:

![The seaplane above a village and a railway bridge, in the morning, at noon, at sunset and at night](docs/day-night.jpg)

You start in a boat and carry packages from village to village, by day, in the morning mist, through thunderstorms and at night. A green flare goes up when they arrive:

![The boat in front of a village, loading at a pier in the morning, in a thunderstorm, and at night with a green flare and northern lights above the village](docs/boat.jpg)

Press B to get on a horse and ride over the land, from a walk to a gallop:

![The horse at a gallop in the evening, a wild herd on the shore, the horse along the beach, and in front of a church](docs/horse.jpg)

Stop in shallow water and the horse drinks. A railway runs through the islands from west to east, over bridges and through tunnels, and a steam train stops at the villages. It brakes when you stand on the rails.

Press E to get off the horse and walk around on foot. Whistle with H and it comes to you, wherever you left it, and P strokes its neck.

People live in the villages: they walk from door to door, talk to each other, look at the water from the piers, wait for the train, and go home at night or when it rains. Other riders travel through the land. Greet them with G and they wave back.

Wild horses graze on the meadows. They run away from a gallop and from a low airplane, but when you come slowly, get off your horse and wait, the lead horse walks up to you. Stroke its neck with P and the whole herd follows you, over bridges and through tunnels.

They came here on a ship. It lies wrecked on the beach south of the pier where you start, and north of the village there is a fenced meadow with a cabin, the house on the map. Lead a herd through the gate and it stays there, also when you start the game the next time (that is saved in `savegame.txt`, next to the models the game loads).

Press B once more for a buggy. When there is a race track nearby you stand in the last place behind the starting line, next to three other drivers. Stop there and the lamps on the gate count down, then it goes three times around. The board on the gate shows your place, the lamps next to it how many laps are left, and a green flare goes up when you finish. The flag on the map is the start of the nearest track, and you can also just drive wherever you like.

The round map in the corner shows the land around you, with villages, rails, ships and trains. The yellow dots lead to the next village, the N shows where north is, and the horse heads show where wild horses live.

![A steam train crosses a bridge between two cliffs, the sun sets behind it](docs/train.jpg)

| Key | |
|---|---|
| W, A, S, D | sail, ride, walk, drive or fly |
| Down, Up | nose of the seaplane up or down. W and Down take off from the water, S slows down to land on it |
| B | change from the boat to the horse to the buggy to the airplane |
| E | get off the horse, or on again when it is close |
| H | whistle for the horse |
| P | stroke your horse or a wild one that trusts you, or pat your horse from the saddle |
| G | greet people and other riders |
| Shift | run |
| Space | load and unload at a pier, drop a package from the airplane, or the handbrake of the buggy |
| R | start or stop the rain, or the snow in the winter |
| F | winter or summer |
| N | skip to the night or to the next day |
| M | menu: travel, weather, what is in the world, picture, sound. The game waits as long as it is open |
| L | searchlight, or the headlights of the buggy |

## Build Instructions

- install `vcpkg` (add it to your path too)
- run `vcpkg integrate install`
- run `./install_dependencies.ps1`
- run `./build_for_vs.ps1`
- go to build, open .sln, build with vs.
- to run, you might need to reconfigure startup project in vs.

If you don't want to use the script you can do the following:
```shell
cmake .. -G " Visual Studio 17 2022 " -A x64 - DCMAKE_TOOLCHAIN_FILE =%PATH_TO_VCPKG%/scripts/buildsystems/vcpkg.cmake 
```
This way is better because your path to vcpkg could be different.

The other branch builds with MinGW (deprecated).

## Testing
- run `\build_with_tests.ps1`
- go to build, open .sln, build with vs.
- run the tests.

To manually build the project with testing included use the `-DBUILD_TESTS=TRUE` flag for cmake.

## Building on Linux/Mac:
- install dependencies which are listed in `./install_dependencies.ps1`.
- build with cmake, use the generator of your preference.

You might need to fiddle with the CMakeLists.txt to include the path to your package manager's include directories, for instance. I have not tested this on another OS yet.


## Resources
- Airplane model by Emmanuel Baranger (helijah), made for FlightGear: https://sketchfab.com/3d-models/aeroprakt-a22-foxbat-23496a87a16d417caeeae4e3fccda43d
- Buggy model by Nick Slough (CC BY 3.0), with other tires: https://poly.pizza/m/eZ_13w7qZh7
- Buggy engine sound by qubodup (CC BY 3.0), changed: https://opengameart.org/content/car-engine-loop-96khz-4s
- Airdrop model: https://sketchfab.com/3d-models/air-drop-cb9c66dc52464a37a84d4ea737b5df2c
- font: https://fontzone.net/font-details/ocr-a-extended
- aircraft propeller sound (truncated): https://youtu.be/IQj6URITLgs
- parachute sound: https://www.zapsplat.com/music/parachute-deploy-open/
- terrain colors: https://www.shadertoy.com/view/MdGfzh
- water impl. inspiration: https://www.youtube.com/playlist?list=PLRIWtICgwaX23jiqVByUs0bqhnalNTNZh
