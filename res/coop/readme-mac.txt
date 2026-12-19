CAESAR 3 CO-OP  -  FOR A MAC
============================

Up to four players build on the same map as allies. Each of you runs a town
of your own, with your own money and people. Goods, trade and temples are
shared, and workers you have no work for work for your allies. The goals of
the mission count for everybody together, and you defend the map together.

Players on a Mac and players on Windows can play in the same game.

You do NOT need Parallels, Windows or the launcher of the original game.


WHAT YOU NEED
-------------
1. Your own copy of Caesar 3. This package does not contain the game itself.
   On a Mac only the FILES of the game are used, see STEP 1.
2. The app in this package (the file "Caesar 3 Co-op.dmg").
   Every player must use the same version of the co-op game. Two different
   versions refuse to play together.


STEP 1: THE FILES OF CAESAR 3
-----------------------------
You need the folder of the game on your Mac: the folder that contains the
file  c3.eng  (together with files like c3.sg2 and a folder "smk").

With the Steam version that is the folder "C3" INSIDE the folder "Caesar 3".
The folder "Caesar 3" itself only holds the launcher (SierraLauncher.exe)
and is the wrong one.

If Steam on your Mac already downloaded Caesar 3:
   In Steam, right-click Caesar 3, choose "Manage" and then "Browse local
   files". Finder opens the folder "Caesar 3". The folder you need is "C3"
   inside it. Usually that is
       Library/Application Support/Steam/steamapps/common/Caesar 3/C3
   inside your home folder (the Library folder is hidden: in Finder open the
   "Go" menu and hold the Option key to see it).
   Do not start the game from Steam: its launcher is a Windows program, which
   is why the Mac talks about Parallels. You only need the files.

If Steam on your Mac refuses to download it:
   Sign in to your Steam account on any Windows computer, install Caesar 3
   there, and copy the whole "Caesar 3" folder to your Mac (USB stick or a
   cloud drive). On Windows it is usually in
       C:\Program Files (x86)\Steam\steamapps\common\Caesar 3
   On the Mac you then pick the folder "C3" inside your copy.

Tip: copy the folder to an easy place, for example into your Documents
folder, so that it is easy to pick in STEP 3.


STEP 2: INSTALL THE APP
-----------------------
1. Double-click "Caesar 3 Co-op.dmg". A window opens that shows the app
   "augustus".
2. Drag the app into your Applications folder.
3. Double-click the app in Applications. The Mac refuses the first time,
   with a message that it "cannot be opened" or that Apple "could not verify"
   it. That is normal: the app is home-made and has no paid signature.
   Click "Done" (do NOT move it to the Bin).
4. Open the Apple menu, "System Settings", "Privacy & Security". Scroll down
   to the line about "augustus" and click "Open Anyway". Confirm with your
   password or Touch ID, and click "Open Anyway" once more if it asks.
   You only have to do this once.

   On an older macOS (before version 15) it is shorter: right-click the app,
   choose "Open", and click "Open" in the message.

   If the Mac says the app "is damaged and can't be opened": open the app
   "Terminal", paste this line and press Enter, then start the app again.
       xattr -dr com.apple.quarantine /Applications/augustus.app


STEP 3: FIRST START
-------------------
1. The first time, the game asks where Caesar 3 is. Choose the folder from
   STEP 1: the folder "C3", the one that contains c3.eng.
   If it says "Wrong folder selected", click OK and pick again: you probably
   chose "Caesar 3", and you need "C3" inside it.
   The Steam folder is inside the hidden Library folder. To get there
   quickly: in the window that asks for the folder, press Command+Shift+G,
   paste the line below, press Enter, and then click "Open" or "Choose".
       ~/Library/Application Support/Steam/steamapps/common/Caesar 3/C3
2. If the Mac asks whether the app may use files in a folder (Documents,
   Desktop, Downloads), click "Allow".
3. If the Mac asks whether the app may find devices on your local network,
   click "Allow". The game needs that to reach the other players.


PLAYING TOGETHER
----------------
One player is the HOST. The city lives on the host's computer, and the host
picks the mission or the saved game.

The host:
1. On the main menu click "Co-op game".
2. Type your name and click "Host a game".
   If the Mac asks whether the app may accept incoming network connections,
   click "Allow".
3. The screen shows a room code of five letters and digits, and the
   addresses of your computer. Tell the others the room code, or an
   address (see CONNECTING below).
4. Go back to the main menu and start a mission or load a saved game,
   as you always do. Everybody who has joined gets the city automatically.

Everybody else:
1. On the main menu click "Co-op game".
2. Type your name and the host's room code (or address), then click
   "Join a game".
3. Wait. As soon as the host has opened a city it appears on your screen.
   You can also join while the host is already playing.

Always use the same name. The game remembers your money by your name, so you
get your own purse back when you play again another day.


CONNECTING
----------
Over the internet (the easy way):
   Use the room code on the host's screen. There is nothing to install and
   nothing to set up on a router. The code is new every time somebody
   hosts; during the game the host finds it in the Co-op menu. The letters
   I and O and the digits 0 and 1 are never part of a code.
   A room code goes through a small service on the internet. A joiner's
   click therefore takes about a third of a second to show; the host has
   no such delay. Everybody needs a working internet connection, and the
   game talks to the service encrypted.
   If a connection drops, the game puts it back by itself: a joiner comes
   back into the game, and a host gets the same room code back.

Same house, same Wi-Fi:
   Use the host's address that starts with 192.168. or 10. That is quicker
   than a room code.

Over the internet without that delay:
   Everybody installs the free program Tailscale (tailscale.com; on a Mac it
   is also in the App Store) and signs in. The host invites the others to
   their Tailscale network ("Share" or "Invite users" on the Tailscale
   website). Then use the host's address that starts with 100.  It works
   like being on the same Wi-Fi.

Over the internet (without extra programs):
   The host opens TCP port 28280 on their internet router and points it to
   their computer ("port forwarding"). The others then join with the host's
   public internet address (search for "what is my IP" on the host's computer).


HOW CO-OP WORKS
---------------
- Your own town: what you build is yours. Only you can change its settings
  (the orders of a warehouse or granary, mothballing and so on). The window
  of a building shows who owns it. If you try to change something of another
  player, nothing happens and a line at the top of the screen says whose it
  is. Clearing is open to all: any player can clear away any building.
- When the host starts a mission, every player is shown its briefing. The
  city is already running behind it: click the button to go to the city.
- The city keeps running behind the window of a building you clicked on.
- The map takes one barracks for every player in the game, whoever builds
  them: two players can have two barracks, four players four. A barracks
  with all its workers trains one soldier every nine days, so a second one
  fills your forts twice as fast. Legionaries still need one weapon each.
- The top bar shows the people of all towns together, the number the mission
  asks for. The Players window shows the people of each town.
- The side bar shows how many workers your town is short of ("Need 120
  workers"), next to how many of your people are without work.
- When a reservoir runs dry, every player gets a red line at the bottom of
  the map; the key for the newest alarm (G) takes you there. The usual
  cause is one piece of aqueduct that enemies broke or somebody cleared:
  the fountains behind it stop, and the houses around them lose their water
  while everything still looks in place.
- Workers: the people who live in your houses work in your own buildings
  first. Those you have no work for go to work for the players who are
  short of workers, and theirs come to you when you are short. Whoever
  they work for pays their wages. People who work for an ally have work:
  they do not count as unemployed in your town. A building finds workers
  when its walkers pass houses, yours or an ally's. The labour advisor
  shows your own people, says how many of them work for your allies or how
  many of theirs work for you, and you set your own priorities there.
- Your own taxes, wages and mood: you set the tax rate (finance advisor)
  and the wages (labour advisor) of your own town. The mood of your people
  follows from your own taxes, wages, jobs and houses, and it decides
  whether newcomers come to your town or people leave it. A town that is
  run badly loses its people; the towns next to it do not. The top of the
  screen shows the people of your own town.
- Your own ratings, one goal: every town has a culture, prosperity and
  peace rating of its own, from its own buildings, people, purse and
  troubles. The ratings advisor shows them next to the large figures, which
  count all towns together. The mission is won with those large figures
  and with the people of all towns together, so you win as a team. Favour
  with Caesar is shared.
- Shared temples: temples, shrines and oracles are for everybody. For the
  culture rating of every town all of them on the map count, whoever
  built them.
- Shared goods: what is in the granaries and warehouses is for everybody.
  What a farm or workshop makes goes to any storage with room for it,
  workshops take their materials from any warehouse, markets fetch from
  any granary and feed the houses of every player, and docks load and
  unload for every warehouse. Goods for Caesar, festivals and games come
  out of any storage. The stock figures on your screens are those of the
  whole map. A cart depot can move goods between any two storage
  buildings.
- Shared trade: what imports cost and what exports bring in is split
  evenly between the players, and so is the price of opening a trade
  route. Trade ships use the docks of every player.
- Your own legions: a legion takes its orders from the player who built its
  fort. You can lend a legion to another player: click the legion, then the
  sign "Lend this legion" on top of its window. Click it again to pass it on
  or to take it back.
- Colours: every player has a colour: blue, green, gold or purple. The roofs
  of a player's buildings have that colour instead of red tiles, and so
  have the flags and banners on them. The soldiers of a player wear it,
  and their standards carry it. The small map in the corner shows every
  building and soldier in the colour of its player. Under a building
  without a roof the ground has a touch of the colour. The Co-op menu
  shows who has which colour.
- Talking: press Enter to type a message to the other players. Press M to
  show them the place under your mouse: it lights up on their map. Press G
  to jump to the place somebody showed you, or to where enemies attack.
  Messages, what the others build and alarms appear at the bottom left.
- Moving around the map: push the mouse against the top, bottom, left or
  right edge of the screen, or use the arrow keys or W, A, S and D. The
  water overlay is now on Shift+W and the damage overlay on Shift+D.
- Your own keys: every key above, and every other hotkey of the game, can
  be changed. In a city open "Options" in the top bar and choose
  "Configure hotkeys"; on the main menu it is under "Options". Click the
  key you want to change, press the new key, and click OK. "Reset
  defaults" brings all the keys back.
- The screen: the game opens full screen, at the size of your screen.
  F6 or Option+Return switches to a window and back while you play.
- Roads, walls, aqueducts, gardens and plazas belong to nobody. Anybody can
  build them anywhere and clear them.
- While a player is away from the game, the others can look after that
  player's town and legions. The protection is back as soon as they return.
- You can repair another player's ruined building: you pay, they keep it.
- Everything that is about the whole map is decided by everybody: trade
  with other cities, festivals, Caesar's requests.
- Money: every player has their own purse, shown at the top of the screen.
  What you build comes out of your own purse, and your town earns and pays
  for itself: the taxes of your houses, the wages of the workers in your
  buildings, the upkeep of your buildings. Trade is split evenly between
  the players. Caesar's tribute is split by the
  number of people in each town. A player who is in debt pays interest on
  their own debt. Somebody who joins a city for the first time gets an
  equal share of the money of the players who are there.
- The Co-op menu at the top of the screen shows every player's money, people
  and the mood of their town, and the money and people of all towns
  together. There you can also give money to another player.
- Pause and game speed are shared: when one player pauses, the game pauses
  for everybody.
- Turning the map turns it for everybody.
- It does not rain in this version. Snow and sandstorms are still there;
  the settings can switch all weather off.
- You win or lose the mission together. At the end the host chooses what
  comes next, and everybody follows.
- The missions of the campaign open one at a time: win a mission to open
  the next one. Everybody who is in the game when a mission is won gets
  the next one, so any of you can host it. A saved game of a later
  mission still loads, and winning it opens the mission after it.
- After the eleven missions of the original game the campaign goes on
  with nine more (missions 12 to 20), made by the Augustus community.
- There is no undo and there are no cheats in a co-op game.
- When somebody leaves, the others play on. When the host leaves, the game
  ends for everybody, so the host should save first (File, Save game).
  To continue another day the host loads that saved game and the others join.
- If your connection drops, the game tries to rejoin by itself for ten
  minutes. Your city stands still meanwhile, and you get your town and your
  money back as soon as you are in again.


UPDATES
-------
The game updates itself. When you start it and a newer version exists, the
main menu shows "New version". Click "Update now": the game downloads the
new version, closes, installs it and starts again. That takes about a
minute.

- Your version number is at the bottom left of the main menu ("Co-op
  version").
- Everybody who plays together should have the same version. If joining
  fails with "The host runs a different version", everybody starts the game
  once and updates.
- "Later" skips the update for now. The question comes back the next time
  you start the game.
- The game needs internet for this. Without internet it simply starts.
- The app has to be in the Applications folder for this. An app that is
  started from the disk image or from the Downloads folder cannot replace
  itself: the game then says so and offers the download page.
- After an update the Mac may ask again whether the game may use a folder
  or find devices on your local network. Click "Allow".
- If updating does not work, get the newest version by hand from
      https://github.com/LuanBosch/caesar3-coop/releases/latest
  (the file Caesar3-Coop-Mac.zip) and install it as in STEP 2.


IF SOMETHING GOES WRONG
-----------------------
"Nobody is hosting a game with that room code"
   Check the code with the host. It changes every time somebody hosts.
"No room code" on the host's screen
   The game could not reach the internet service for room codes. Check the
   internet connection and host again, or let the others join by address.
"Nobody is hosting at that address"
   Check the address, check that the host clicked "Host a game" first, and
   that the host's firewall allowed the game.
"The host runs a different version"
   Somebody uses an older package. Everybody must use the same version.
The city jumps for a moment
   The game noticed that two computers did not agree and gave everybody the
   host's city again. Nothing is lost. A Mac and a Windows computer playing
   together is new, so if it happens often, tell Luan what you were doing
   just before.
The app does not open at all
   See STEP 2, points 3 and 4.


LICENCE
-------
This is a changed version of Augustus (github.com/Keriew/augustus), an
open-source engine for Caesar 3, licensed under the GNU Affero General Public
License version 3 (see LICENSE.txt). The source code of this version is in
the folder "source", and the source code of every later version is at
https://github.com/LuanBosch/caesar3-coop
Caesar 3 itself belongs to its publisher and is not part of this package.
