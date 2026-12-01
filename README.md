# Parts

Parts shows this computer as a 3D model and lets you plan an upgrade by swapping parts. It reads the processor, memory, graphics, drives, and board, puts the planned build beside the current one, and warns when a swap cannot work.

![A planned processor that cannot replace a soldered one](screenshot.png)

Drag either model to turn both. The part you select lights up. A swap that cannot work turns red, and the reason is written under the two machines.

Memory modules are shown as one total when the firmware table is not readable from your account. The model limit is still checked when the computer is a known model. A soldered processor cannot be swapped. A desktop card does not fit a notebook. An external GPU is offered when a Thunderbolt controller is present, and it does not replace the internal graphics.

## Shortcuts

| Key | Action |
| --- | --- |
| Space | Swap in the chosen part |
| Up / Down | Select the previous or next part |
| Left / Right | Choose the previous or next upgrade |
| A / D | Turn the model |
| R | Reset the plan |
| Ctrl+S | Save the plan |
| ? | Show or hide the shortcuts |
| Q | Quit |

Q asks before discarding an unsaved plan. The plan is saved to `~/.local/state/parts/plan.json`.

## Commands

```
parts scan --json
parts check --json
```

`scan` prints the parts read from this computer. `check` reads the saved plan and exits 1 when a swap cannot work. Both accept `--json`.
