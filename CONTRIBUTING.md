# Contributing to Past the Bezel

Start with something you can demonstrate. A short report about an interaction that felt wrong is as useful as a patch. You don't need a headset or permission to start a discussion.

## Pick an experiment

| If you have… | Try this | Tell us… |
| --- | --- | --- |
| A browser | Type a sentence, hold the first frame and interrupt a move. Try it with the keyboard alone. | Where did you expect focus to go? What made you hesitate? |
| A Linux desktop | Share a disposable editor window with an ordinary viewer, cover it, move it off the visible desktop and open a modal dialog. | Which frames and dialogs arrive? Does any unrelated content appear? |
| A headset | Register a screen, mark its four corners, turn away, then look back. Repeat after recentering. | How far off are the corners in millimetres? Which device, runtime and method did you use? |
| Two different headsets | Independently locate the same physical target and place a virtual cross on it. | Do both people agree on the point? What happens with the internet disconnected? |

Use synthetic content. Keep names, private screens, camera footage, credentials, device IDs and maps of your home out of public reports. A sketch is fine.

## Share a result

Describe the setup, what you tried, the expected result and what actually happened. Include the step that failed and any prompts or permissions involved. A small reproducible example is ideal.

Keep pull requests focused on one observable change. A larger proposal is easier to discuss with a concrete example and a failure case. Put hardware-specific assumptions in the adapter that needs them and explain the fallback for other devices.

## Test the KWin prototype

See the [KWin instructions](kwin/README.md#tests) for offscreen Qt tests, an isolated Wayland round trip and manual checks with a second display. The QML controller and the browser model have separate test suites.

## Run the simulation

Open `demo/index.html` directly. The browser reads the scripts next to the file. There is no package installation step.

Run the handoff model tests from the repository root with Node.js 22 or later.

```sh
node --test tests/*.test.cjs
```

For UI changes, also exercise the steps in the [README](README.md#browser-simulation). Try cancelling a drag with Escape and unplugging the simulated headset while it owns the note. Make sure a late acknowledgement cannot pull the note away again.

The repository uses [MPL-2.0](LICENSE). Please keep the license notice in source files and only submit work you can share under those terms.
