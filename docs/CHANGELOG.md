# Changelog

## {VERSION}

A big one: a mountain, a harbour hamlet, rooftop venues, boats that ride the waves, thrown people and bigger explosions, a keyboard and mouse, plane sounds, a new radio station, and smoother traffic. If you have an earlier version, run the new `Setup.exe` over it.

**New places and a better-looking world**
- Frostcap Peak: a snow-capped mountain on the north coast, with a trail to the summit, landmarks on the way and a ski jump off the top. The north and west coasts are closed by a new coastline with beaches, headlands, cliffs and a gravel coast track.
- Gullwater Hamlet: a small fishing village below the mountain, with a cobbled square, cottages and gardens, a harbour and a jetty where boats wait for you.
- Six rooftop venues on the city's towers (Sky Pool 32, Cloud Garden, The Gilded Brick, Helix Lounge, Club Apex, Starlight Cinema), with lifts up from the street. Their names show on screen when you arrive.
- King's Green, a little medieval hamlet below King's Castle, with a blacksmith built from a real LEGO set design.
- Saltwind Downs got a makeover: a lighthouse and keeper's cottage, wind turbines, a stone circle, an old ruin, salt pans, and smoother hills.
- The mod's brick buildings now look like shiny LEGO plastic, with studs. Brick steps have small ramps, so you can walk up them.
- The new areas can be seen from far away, and they load before you get there.
- The lakes in the Wilds are real water now.
- The pool rooms in the BlockRooms are shiny, with water that looks like water, an echo like a big indoor pool and splashes when you walk in it.
- Ground textures blend naturally (grass into rock into sand) on all the new land.
- The map zooms out to the whole world and shows Frostcap Peak and the new coast. The area names on the map include Gullwater.
- When you enter a part of a district, its name shows on screen, as the game does for its big districts.
- Graphics fixes: the dark line on the ground a few steps ahead is gone, the checkerboard pattern on shaded brick walls is gone, the sky reaches the horizon (no black strip), the sea reaches the edge of the world and depth of field no longer cuts off the colour grading.

**Getting around**
- Keyboard and mouse: W and S now drive cars and boats, the mouse turns the camera, and V steps the camera distance in or out (on a controller: hold D-pad Up). Each player keeps their own distance.
- Vehicle camera: turn the camera freely with the right stick in any vehicle; it drifts back behind you only after a moment, and it no longer dips under the car or the jetpack.
- Sprint on foot: hold the left stick in (or Shift).
- Boats: the boat you drive now rides the swell, jumps off waves and wakes, slams back down, gets up on the plane at speed and can slide its stern round. The horn is a boost on fast boats. There is no invisible wall at sea any more.
- Boat traffic: cruisers, fishing boats, speedboats, a harbour patrol and a ferry, each going its own way, where you can see them.
- Aeroplanes have engine and wind sounds, a stall rumble, tyre chirps and gear sounds, and white vapour trails from the wingtips in hard turns.
- Off-road vehicles keep their grip on grass, sand, dirt and mud.
- Completed side missions can be played again: time trials, boat races, free-running trials, vehicle robberies, robber garages and gang fights start again at their usual place. Nothing in your save changes (no second gold brick). Switch it off with `replay_side = 0` under `[general]`.

**A livelier city**
- Car explosions are bigger: a proper fireball, flying bricks, camera shake, a shockwave that shoves nearby cars, and now and then a chain reaction.
- People hit by cars or thrown by blasts tumble through the air with real physics, bounce off cars and walls, and get up again. Kid-friendly: nobody gets hurt.
- The city follows the clock: busy streets by day, nightlife at night, quiet early mornings.
- Street scenes keep happening while you are wanted, people chat near you and cheer your jumps, and villagers react to cars and danger.
- Police chases: at higher wanted levels the police set up roadblocks on the road ahead.
- Traffic stops for cars and people again in busy places. The game keeps room for 64 things that traffic has to avoid, and the mod's extra people and cars filled it; there is now room for 128. If the game ever fails to start after this update, set `avoid_places = 64` under `[traffic]` in `LCUMod\lcudrive.ini`, and please report it.

**Radio**
- A new station: Stud House 102.5 (house music), and new songs on other stations.
- My Music: put your own music files in `LCUMod\Radio\My Music\<station name>` and they play on that station, with its DJ and ads (`My Music\README.txt` explains it).
- Mod Options → Radio and Co-op has a Radio Music choice.
- Stations with several jingles now rotate through them.

**Frantic Fares, rain and waypoints**
- Frantic Fares: the taxi minigame the game shipped but never started now runs. Find the taxi rank at Cherry Tree Hills, get in the taxi and press A or LB to start a shift, then deliver five customers for studs. It has its own HUD, made from the game's original unused art: a fare meter, destination banners and the title. That art comes from your own game files, so Setup builds it on your PC (it is not in the download). Switch the HUD off with `taxi_hud = 0` under `[general]` in `LCUMod\lcudrive.ini`.
- Rain now falls in the world instead of on a flat layer over the screen. It stays behind walls and the ground, moves with the world when you turn and drive, leans with the wind and splashes near you. The old flat rain is still there (`rain_look = 0` under `[weather]`). Drop size and density can be tuned (`rain_drop_size`, `rain_density`).
- The old "3D Rain (Experimental)" switch now gives the game's own rain everything it needs to draw. It is still experimental and off by default.
- View distance: two settings under `[gfx]`. `view_distance` (1.0 = the game's own) loads more of the city around you, and `area_distance` (10 = the game's own) makes the new areas start loading from further away. Both cost memory, so they ship at the game's own values.
- Waypoints on the new land: the map lets you set a waypoint in Port Atlas, Woods West, the Wilds and its villages, Saltwind Downs and Herring Cove, and the SatNav finds a route there along the new roads. Switch it off with `enable = 0` under `[waypts]`.
- The first mission's "set a waypoint to Cherry Tree Bank" step works with the bigger map.

**Fixes and help**
- Fixed a crash in the game's script engine that the mod's new traffic could set off.
- Co-op: each player's plane, helicopter and sprint button follow that player's controller.
- The game's table of character types is doubled (1,024 to 2,048). If the game ever fails to start after this update, put an empty file named `lcu_stock_char_table.txt` in the game folder to switch this off, and please report it.
- A bug report helper: `LCUMod\Collect bug report` (or the **Bug report...** button in Setup) puts the mod's log, your mod settings and the game's newest crash dumps into one zip on your Desktop, ready to attach to a GitHub issue. It sends nothing anywhere.
- Setup and the uninstaller are built in a more ordinary way, to give antivirus programs fewer reasons to flag them: real version details, standard Windows build settings, and the uninstaller removes itself by running a copy from your temp folder instead of a hidden command window.
- The mod's log names the installed version at the top, and once a minute notes how full the game's fixed-size tables are and how much memory is free.
- The mod reads its settings file faster.

**In the files, but off by default**
- New side missions and activities: Tick Tock Trial, Paramedic Panic, Hectic Harvest, Alien Abduction, Catch the Thief, Bus Driver, activities in the new areas (a flag on Frostcap Summit, Summit Run, Wilds Rally, lost cats, landmarks) and disguise outfits to find in the world. They are switched off until they have been tested properly; a later update will switch them on.
- Four-player co-op (experimental): players 3 and 4 can join on a third and fourth controller, with a split screen for three or four, their own cameras, hearts and studs, and a "P3" / "P4" badge. It has only been tried on my PC. To try it, open `LCUMod\lcudrive.ini`, go to `[fourp]` and set `probe = 1`, `ports = 4`, `join3 = 1`, `split_test = 1`, `view_test = 1`, `pip_test = 1`, `game2_test = 1`, `guest_test = 1` and `layout3 = 1`. Then in co-op press A on the extra controller to join, and hold BACK for 2 seconds to leave. Save first, and set them back to 0 if anything goes wrong.
- Weapons on foot: LEGO blasters, a rocket launcher and a bat. Someone who is hit breaks apart into bricks and drops studs. To try them, set `enable = 1` under `[weapons]`; D-pad Down picks a weapon and RT fires (keyboard: Ctrl+Alt+G and Ctrl+Alt+K).

## 0.1.2

The co-op crash fix. If you have an earlier version, run the new `Setup.exe` over it.
- Crashes after a minute or two of two-player, and now and then in busy places alone: fixed at the root. The game keeps a table of every loaded piece of the map with room for 2,048, and the mod's new areas had nearly filled it. The table now holds 4,096. (0.1.1 only caught some of the crashes this caused.)
- Traffic on the new roads now has drivers. The game only seated them inside the original city.
- The mod's log says at start whether the bigger table is in use, and how full it gets.
- If the game ever fails to start after this update, put an empty file named `lcu_stock_level_table.txt` in the game folder to switch the bigger table off, and please report it.

## 0.1.1

Fixes and small changes.
- Co-op: fixed a crash that could happen a minute or so into a split-screen session, when part of the map unloaded.
- Falling through floors: fixed on the train bridge from Fresco to Port Atlas, the sky rail, the Fresco Quay footbridge and steps, and some hills in Saltwind Downs and the Wilds.
- Police: pulling a driver out of a car now gets you noticed, and a police car more so. Not when you wear a police uniform. Empty parked cars don't count.
- West docks: a tidy-up. A proper road surface, no more queue of stuck cars, fewer invisible walls, missing collision filled in, more people and life.
- Sharks: the deep-water shark is now rare and only comes after a long swim, as it was meant to.
- The mod's log now records the game's own script errors, which helps with bug reports.

## 0.1.0 - first public release

Everything is new in this release:
- Driving: a new handling model (engines, gears, tyres, grip, drift and traction settings), motorbike engine and stunts, a jetpack with no height limit, a faster sky rail, a DIY car garage, marinas and boat traffic.
- Aircraft: helicopter rotor physics, no invisible walls, parachute, crash damage, an airliner at the airport.
- Police: a wanted system with officers on foot, police boats and helicopters, an on-screen wanted meter, a quicker busted; "Return to Police Station" drops you outside; story missions keep their own rules and make the radio news.
- City: day and night with real headlights and street lamps, weather that changes by itself (showers, clouds, mist, storms; rain into the distance, never indoors), street life and voices, animals, a car radio, a graphics pass.
- New places: Port Atlas, Woods West, the Wilds and its villages, new docks, traffic with a countryside mix (police and fire trucks included) on every new road, a map of the new land, Herring Cove, Saltwind Downs, castles, and something hidden.
- Co-op: per-player controllers for the mod's buttons, split cut-scenes.
- Mod Options in the pause menu for all of it.
- Setup / Uninstall: game check, save backup, PATCH.DAT rebuilt from the player's own game files, exact uninstall.
