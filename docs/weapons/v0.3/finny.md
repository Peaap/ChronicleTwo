# Aquarium and Finny Frenzy

These adjustments apply to Enhanced. Other presets retain the existing rules. Switching presets keeps fish stats already earned.

## Preparing a fish

- A targeted +1 gain gives two points until the stat reaches 40. At 39 it gives one. Growth, feeding limits, sex changes and rest times are unchanged.
- Evy and Potato Cake train stamina. Carrot and Minon train boost. Mimi and Petite Fish train endurance. Togecchi and Batton train tenacity. Electric Worm gets no extra stat. Battle training uses the same early gains in the active tank and during background training. The six-hour background interval and five HP cost stay in place.
- For each stat, the child inherits the higher parent value plus one fifth of the lower value, rounded down. The previous share was one seventh. Each stat still caps at 100 and the existing limit of 400 total points still applies. At that limit the game can redistribute points.
- The first entry uses full stamina. Each additional entry before recovery costs 5% of base stamina up to a 40% penalty, rounded to the nearest point. A fish with 80 stamina races at 80, 76 and 72 on successive entries instead of 80, 72 and 64. The heats of a single entry share the penalty.

## Prize choice

The first heat requires first place, the second requires top two, and the final pays the top three. The save tracks class wins across fish. Individual fish still follow the existing eligibility rules.

| Class | First win | Second win | Later wins | Optional replacement from win two |
| --- | --- | --- | --- | --- |
| Beginner | Mardan Sword | 3 Gold Bars | Plum Rice Ball | 3 crystals |
| Junior | Garayan Sword | Aquamarine | 4 Sea Dragon Crystals | 4 crystals |
| Senior | Mardan Garayan | Diamond | 7 Power Crystals | 5 crystals |
| Master | Sun Stone | Diamond | 1 Final Bomb | 6 crystals |

Choose Power, Protector, Flame or Chill. Keep or cancel preserves the listed prize. The host announces and grants one stack through the existing inventory overflow flow. The first two listed prizes retain their original quantities. The unlimited group starts at win three. See [repeat reward rates](rewards.md) for the assumptions behind the caps.

## Checks

The Windows-native test filter includes AquariumBalance and EventScriptFishRace. Run luau-harness with the scripts root and tools/luau/finny_prize_test.luau for simulated choice coverage in six languages.

Run these from the checkout using a staged executable and an extracted data path. The ceremony driver creates disposable profiles and uses controller input at native 60 Hz with interpolation off.

    python tools/finny_replay.py --exe EXE --data DATA --output CEREMONY
    python tools/timing_replay.py --exe EXE --data DATA --output TIMING --stats --case fishing --case fishing-bite --case fish-race --case aquarium-feed --case aquarium-battle --case aquarium-breed --case spheda --case spheda-best --case spheda-score --case spheda-repeat --case spheda-retry
    python tools/weapons/minigame_rewards.py TIMING CEREMONY

The ceremony replay jumps to event 502 with a seeded final result. It covers a first win, a crystal exchange with a full inventory, a Master exchange, keeping the Master prize and cancelling the Beginner exchange. In the full bag it swaps the crystals for bread and combines two bread items. After each award the driver checks the next prize, creates a new campaign slot, clears the live award and win counter, then loads the same slot twice. It checks the inventory and win counter after each load and inspects the slot JSON independently. It does not exercise a physical controller, skip during the ceremony or qualification through three live heats.
