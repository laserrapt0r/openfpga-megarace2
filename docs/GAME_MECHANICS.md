# MegaRace II: Game mechanics

**English** · [Deutsch](SPIELMECHANIK.md)

**Basis:** This describes the program of the German GOG version 1.01; the English and French versions contain the same code. Statements marked **(measured)** were also checked in running races on a PC. Everything else comes from examining the program and has not been verified by playing. Assumptions are marked as such.

## The essentials

- **All 14 cars have the same top speed**, acceleration and braking. The mph, engine and fuel figures in the shop are plain text. There is no fuel tank.
- The cars differ only in **steering and grip**, and there are just three chassis types.
- **Opponents may drive 10% faster than the player.** Those behind make use of it, those in front slow themselves down.
- Ordinary opponents only shoot at the player **after the two cars have damaged each other**. A single bump is enough.
- The **shield for $1,500** absorbs as much as a full repair for $10,816. It is the best purchase in the game.
- **Walls cost no energy**, only weapon hits and collisions with other cars do.
- In the original game, cheats exist only as **start parameters**.

## 1. What the figures in the shop mean

### Top speed

The game uses its own units, not mph. The limit does not depend on the car:

| Who | Limit | Ratio |
|---|---:|---:|
| Player, any car (measured) | 1036 | 100% |
| Opponents (measured) | 1140 | 110% |
| Opponent with the "chaser" trait (measured) | target 1290 | 125% |
| Player with the start parameter `speed` (measured) | 1382 | 133% |
| Reverse, everyone | 691 | 67% |

The Vipper with "125 mph" is therefore exactly as fast as the BenHur 2000 with "116 mph".

### Engine

No effect. Throttle, coasting and brake use the same values for every chassis (400, 200 and 500). Top speed is reached from a standstill after about 2.6 seconds (derived from the measured acceleration of about 400 per second).

### Fuel

No effect. There is neither a tank nor consumption, and the driving physics never look at the fuel. "Guacamol" and "Ice-Tea+Milk Cloud" are jokes.

### The real difference: the chassis

| Chassis | Cars | Maximum steering angle | Steering rate | Lateral grip | Longitudinal grip |
|---|---|---:|---:|---:|---:|
| **1, balanced** | Thunder V, Strata VII, MyWay, Condor, Flyzz | 6144 | 11520 | 1500 | 1910 |
| **2, grippy** | Vipper, CoCoon, Traction XII, Flyzz II, Blatt 96 | 7168 | 10368 | 1540 | 1950 |
| **3, nervous** | Astra B, BenHur 2000, Futura IV, TonnCar | 5120 | 12800 | 1420 | 1820 |

- **Chassis 2** has the largest steering angle and starts to slide last, but responds a little more slowly. On paper it is the best one.
- **Chassis 3** responds fastest, but has the smallest steering angle and starts to slide first.
- The differences in grip are small, about 8% between the best and the worst value.

The chassis types are simply assigned in rotation. They have nothing to do with price or description.

### Which car is worth buying?

| Price | Car |
|---:|---|
| $20,000 | Thunder V, **Vipper**, Astra B (the three starting cars) |
| $25,500 | Condor |
| $26,000 | BenHur 2000, Blatt 96 |
| $26,750 | TonnCar |
| $27,000 | Strata VII |
| $27,300 | Flyzz II |
| $27,500 | Flyzz |
| $28,000 | CoCoon |
| $29,000 | Traction XII |
| $30,000 | MyWay |
| $30,100 | Futura IV |

**Recommendation: the Vipper from the start.** It already has chassis 2, and no more expensive car drives better. Changing cars is only worthwhile for the looks. The old car is not taken in part exchange, but the new one comes with full energy.

### Sliding only slows the player down

When the player's car slides, it loses speed, and throttle and brake are temporarily weaker. Both effects are switched off for opponents, and their wheels follow separate, more generous grip limits. Clean driving therefore achieves more than any new car.

## 2. Rubber banding

Rubber banding exists and works in both directions. Every opponent is continuously given a target speed that depends on its position relative to the player. The game measures distances in track segments. At the start the cars are about 5 segments apart.

### Opponents behind the player

- **Far behind:** The opponent aims for 1140, 10% more than the player's top speed. It cannot be shaken off on a straight.
- **Close behind:** It drops to 1036. At a distance of 4 segments or less it adopts the player's current speed and stays right behind.
- **Exception:** While the player is among the first three, the cars in the last two places only aim for 1036. They no longer catch up.

In the measurement the player was leading: places 2 to 6 had a target of exactly 1140, places 7 and 8 exactly 1036.

**How close is "close"?** That depends on track and position. For the leader in the first round the limit is:

| Track | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---:|---:|---:|---:|---:|---:|
| Segments | 6 | 5 | 4 | 3 | 2 | 1 |

With every track the pursuers stay at full speed for longer. This is the most important part of the rising difficulty. The further back the player is, the smaller the limit becomes.

### Opponents ahead of the player

- The basic target is the player's top speed, 1036.
- With a lead of more than 20 segments, the target drops by **1 per segment**.
- Half of the difference to 1036 is removed at the end. A lead of 200 segments therefore costs the opponent about 100, or roughly 10%.
- An opponent ahead does not normally drive faster than 1036.

Example from the measurement with the player standing still: with a lead of 70 segments the leader had a target of 960, with 190 it was 910, and with 1,000 only 830.

### Details

- Bends, evasive manoeuvres, obstacles and driving up close lower the target speed further.
- Cars further back receive a small bonus, 8 per place.
- A deficit is therefore made up against slowed-down opponents, while a lead has to be defended against unrestrained ones.

## 3. How the AI behaves

### Steering and choice of lane

- Every opponent continuously evaluates what is to its left and right: cars, missiles, mines, obstacles. It moves to the side with less danger.
- The same applies to the choice of branch where the track splits. The AI specifically takes the player's route into account.
- There are no weapons in the final. There the opponents mainly follow the line of nearby cars.

### Traits per track

Some opponents have a special role. It is tied to the grid position, not to the car model. "Opponent 1" starts the first round right next to the player. All traits are switched off in the final.

| Track | Opponent 1 | Opponent 2 | Opponent 3 |
|---|---|---|---|
| 1 Foundry | chaser | – | – |
| 2 Tibet | blocker | chaser | – |
| 3 E-Terrestrial | reverser | follower | chaser |
| 4 Moonbase 9 | blocker and weaver | chaser | – |
| 5 Bayou | reverser | lane crosser | blocker |
| 6 Bronx | chaser and follower | blocker | – |

- **Chaser:** races up from behind at 1290, without an upper limit. Once it has reached the player it drives normally.
- **Blocker:** drives closely ahead of the player and takes over the player's lane to prevent overtaking.
- **Weaver:** swings from side to side 2 to 15 segments ahead of the player.
- **Lane crosser:** moves onto the player's line some distance ahead.
- **Reverser:** suddenly shifts into reverse on straights, 7 to 12 segments ahead of the player.
- **Follower:** stays 2 to 6 segments behind the player and imitates the player's moves.

**The wrong-way driver:** In the first round, the car in last place may turn round and come towards the player. The conditions are that its shield is gone, that it still has at least 30% energy and that it has no trait. That this is meant as a kind of revenge is an assumption.

### Grudges: when opponents shoot

Every car keeps an account of every other car. With each hit and collision **both** accounts rise, the victim's a little more. When a car is destroyed, the account held against it is cleared.

- **Without a grudge an ordinary opponent does not shoot.** Whoever gets through without bumping into others is mostly left alone.
- A single collision is enough to enable small missiles.
- A grudge also makes the opponent slightly faster.
- The AI only attacks the **nearest** car, from a distance of 5 segments, and checks its aim first. Opponents therefore also shoot at each other (measured).

| Opponents' weapon | Range | When |
|---|---|---|
| Small missile | 30 segments | with a grudge; no longer once the target has less than about 8% energy |
| Medium missile | 100 segments | against other opponents; against the player only in the Bronx |
| Large missile | 150 segments | from the second lap, with a grudge and when the target is almost on the same line |
| Mine | backwards, from 10 segments | with a strong grudge |
| Oil | backwards | with a grudge, preferably in bends |

**Special case Bronx:** From the very beginning, opponent 1 holds a fixed, very strong grudge against the player only. It shoots without provocation, including medium missiles. When it is ahead, it brakes hard and waits for the player. It is effectively the final boss.

## 4. Energy, shield and weapons

Energy and shield have 256 points each. Damage hits the shield first, the rest is taken from the energy. A damaged car is not slower. At zero it is destroyed.

| Hit | Damage | Hits until destroyed without / with a full shield |
|---|---:|---:|
| Kard (small) | 10 (4%) | 25 / 50 |
| Boomer (medium) | 26 (10%) | 10 / 20 |
| Hi-Trax (large) | 65 (25%) | 4 / 8 |
| Mine | 26 (10%) | 10 / 20 |
| Oil | 0 | only spins the car |
| Collision | 1 to 2 at most | – |
| Wall | 0 | – |

- **The shop sells the mine as "Damage: High", but it only does medium damage.**
- **Oil** sends a car into a spin for about a second. According to the shop it lasts two laps. In fact it disappears after 3,000 frames, or about two minutes.
- **Only the Hi-Trax steers itself.** However, it follows the middle of the track rather than a particular opponent.
- The smaller a missile, the faster it is: Kard before Boomer before Hi-Trax.

**Opponents start every race fully restored** (energy and shield measured). Each has 20 small, 8 medium and 4 large missiles, 6 mines and 2 oil slicks. The player's energy, shield and ammunition, on the other hand, carry over from race to race.

## 5. Money and shop

### Income

Half of the points are paid out as money, in the final only for the win.

| Place | Round 1 | Round 2 | Round 3 |
|---:|---:|---:|---:|
| 1 | $5,000 | $8,000 | $6,000 |
| 2 | $3,000 | $5,501 | – |
| 3 | $2,500 | $4,501 | – |
| 4 | $2,000 | $3,502 | – |
| 5 | $1,500 | $2,502 | eliminated |
| 6 | $1,000 | $1,503 | eliminated |
| 7 | $500 | $1,003 | eliminated |

The maximum per track is therefore $19,000, plus the prizes behind the doors.

### Prices

| Item | Price | Resale | Included | Maximum | Single shot |
|---|---:|---:|---:|---:|---:|
| TRax L9 (Hi-Trax, large) | $2,000 | $1,000 | 4 | 10 | $500 |
| TRax L6 (Boomer, medium) | $1,500 | $750 | 10 | 20 | $375 |
| TRax L3 (Kard, small) | $1,000 | $500 | 12 | 25 | $250 |
| Mine dropper | $1,000 | $500 | 4 | 10 | $200 |
| Oil dropper | $1,000 | $500 | 4 | 10 | $200 |
| Shield | $1,500 | $750 | 256 points | – | – |
| Repair | $169 | – | 4 points | 256 | – |

The starting money is $25,000. After buying the first car, $5,000 remain (measured). The car already carries 12 small and 20 medium missiles and 2 mines, but no shield.

### Ways to save money

1. **Shield instead of repair.** One point of protection costs about $6 as a shield and about $42 as a repair. Repairs are only worthwhile as far as necessary.
2. **Sell the launcher and buy it again instead of buying ammunition.** The resale price does not depend on how full the launcher is:

   | Launcher | Replaced by selling | Same amount as single shots |
   |---|---:|---:|
   | L9 (4 shots) | $1,000 | $2,000 |
   | L6 (10 shots) | $750 | $3,750 |
   | L3 (12 shots) | $500 | $3,000 |
   | Mines or oil (4 shots) | $500 | $800 |

   Remaining ammunition is lost in the process, so this only pays off once the launcher is almost empty.
3. **Replace a damaged shield.** It also always brings $750, so a fresh one costs only $750.
4. **Do not buy weapons before the final.** They are disabled there. The shield still works.

Tips 2 and 3 follow from the prices in the program. They have not been tried out in the shop.

## 6. How the championship works

| Round | Cars | Laps | Weapons | Needed to advance |
|---|---:|---:|---|---|
| 1 | 8 | 5 | yes | any place but the last |
| 2 | 7 | 5 | yes | places 1 to 4 by **points from rounds 1 and 2 combined** |
| 3 | 4 | 3 | no | the win only |

- The number of cars and laps in rounds 1 and 3 has been measured.
- If the player's car is destroyed, the championship ends, regardless of the position.
- Round 2 is worth more points (16,001 for the win instead of 10,000), so a weak first round can be made up for.
- The opponents' car models are drawn at random at the beginning. This has hardly any influence on their strength.

## 7. Cheats

No key combinations during the race and no secret player names were found. However, the PC version knows start parameters, for example `M.EXE cheat money`. They have to be spelled as shown in the table.

| Parameter | Effect |
|---|---|
| `money` | starting money $99,999 instead of $25,000 (measured) |
| `speed` | player's top speed 1382 instead of 1036, faster than any ordinary opponent (measured) |
| `map` | shows a track map with the cars at the top right during the race (measured) |
| `cheat` | track selection before a race; a race that is quit counts with the current position instead of ending the championship. In last place it ends anyway |
| `nblaps 2` | is meant to set the number of laps **but has no effect**: the start of the race always sets 5 or 3 laps (measured) |
| `debug` | additional displays and keys for the developers; nothing is visible without pressing a key (measured). The O key switches on an edit mode in which hits do not count, I switches it off |
| `NOLANCE` | is meant to leave out the Lance Boyle videos, has to come first. In the test the game stopped at the start of the race with a black screen (measured) |
| `testlance`, `testprize`, `testprice` | play videos of Lance Boyle and the prizes |
| `testjoy` | joystick test |
| `GAME` | skips the intro |

## 8. Curiosities

- **Two kinds of graphics in one race:** From about a third of the top speed, the track is a pre-rendered film whose speed follows that of the car. If the car is too slow or stands sideways, the game switches to graphics calculated in real time. This explains the change in the picture after accidents.
- **Parked cars:** In the final, the four eliminated cars are still standing beside the track internally and count as places 5 to 8 (measured).
- **Contradictions in the manual:** For the second round it mentions seven cars in one place and six in another. In the program there are seven.

## 9. Short strategy

1. Buy the Vipper and spend part of the rest on a shield. $3,500 remain.
2. Avoid bumping into others in round 1. Then there is little shooting.
3. Do not take the lead too early: the leader faces the full chase. It is safer to stay with the others and overtake on the last lap.
4. When buying single shots, the Hi-Trax gives the most damage per dollar and the Kard the least. When replacing launchers, the Boomer comes out on top.
5. In round 2 the total points count. After a win in round 1 a decent place is enough.
6. In the final only clean driving counts, because sliding slows down the player but not the opponents.
7. In the Bronx, eliminate opponent 1 early or keep a distance.
