# Alert words

Words or phrases that make a channel message count like an @mention of you. They work the same way as alert words in MeshCore Open TAK.

When a channel message contains one of your alert words, you get:

- the blue @ on the channel in Chats
- the @ mention sound, if it's on (Settings › Sound › Play a sound for)
- the at-a-glance card when the screen is dark
- an entry in the Mentions list
- the mention colour on its bubble

## Matching

- **Whole words, any capitals.** "ice" matches "ICE" and "Ice," but not "nice" or "icecream".
- **Phrases match as written.** The words must be in order, with any spaces between them.
- **Capitals fold** for English, accented Latin letters, Greek and Cyrillic.
- **Only the message itself is matched**, not the sender's name.

## Setting them up

- **For every channel:** Settings › Sound › Alert words in all channels. Up to 16 words.
- **For one channel:** open the channel's menu (long-press it in Chats) › Alert words. Up to 8 words.
  - **My global words too** switches the all-channel list on or off for that channel.

Tap a word to remove it.

**Sound in muted channels** is on by default. It lets an alert word chime as a mention in a channel muted for messages but not mentions. With it off, the badge and the Mentions list still show alert words, but they sound like ordinary messages.

## Storage

The lists stay on the standalone and nothing about them goes over the air. The app keeps its own list on the phone, and the two aren't synced.

**Cost:**
- At most about 8.6 KB of PSRAM, for 24 channels with full lists.
- A few small entries in NVS.
- No internal RAM to speak of.
- With no alert words set, no matching runs at all.

The matching code is in `src/ui-touch/AlertWords.h`, tested by `test/test_alert_words.cpp`.
