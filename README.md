# Goldberg Chess

Chess on a globe. The board is a Goldberg polyhedron GP(3,0): 92 cells (80 hexes and 12 pentagons), with the two pole pentagons left open as mounting points, so 90 playable cells. Play a friend on the same screen or the computer, with hints, a blunder warning, an explore mode and illustrated guides to how each piece moves.

The whole game is one file, `index.html`. It needs no server, account or build step: the computer opponent (a search engine compiled to WebAssembly, judging positions with a small trained network) is stored inside the page and runs in the player's browser.

## Publish it with GitHub Pages

1. On github.com, create a new **public** repository named `goldberg-chess` (no README, no license; this folder has its own).
2. Upload this folder. Either:
   - drag `index.html`, `README.md` and the `tools` folder onto the repository page ("uploading an existing file") and commit, or
   - from WSL in this folder:
     ```
     git init -b main
     git add .
     git commit -m "Goldberg Chess"
     git remote add origin https://github.com/YOUR-NAME/goldberg-chess.git
     git push -u origin main
     ```
3. In the repository: **Settings → Pages → Build and deployment → Source: Deploy from a branch**, branch `main`, folder `/ (root)`, Save.
4. After a minute the game is live at `https://YOUR-NAME.github.io/goldberg-chess/`. Share that link.

To update the game later, replace `index.html` (upload it again, or commit and push); Pages republishes within a minute.

## Feedback form

The page links to a feedback form of your choice; until you set one, the feedback section and button stay hidden.

1. Make a Google Form (forms.google.com). Useful questions: how fun it was (1–5), whether the hints and warnings helped, whether checkmate felt reachable, anything confusing or broken, a paragraph box for "paste your game's moves here".
2. Press **Send**, choose the link icon, copy the link.
3. In `index.html`, find `const FEEDBACK_URL='';` and put the link between the quotes.

Players can press **Copy this game's moves** and paste them into the form, so you can replay what happened.

## Rules in brief

Pentagons are the board's edges: a straight or diagonal move stops on entering one. Straight moves also stop on entering a face-center hex. Diagonals stop just past a pentagon's edge. Pawns step toward the enemy mount and capture one diagonal step forward. Each side has a bishop (60 cells) and an abbot (the 30 pentagons and face centers; it can't be captured while standing on a pentagon). The queen moves like a rook plus one diagonal step. Checkmate wins 1–0; stripping the enemy to a bare king wins ¾–¼. The full rules and piece drawings are on the page itself.

## Updating the computer opponent

The engine and network come from the `goldberg-deep` project (in `C:\Projects\goldberg-deep`). After changing the engine or training a new network there:

```
sudo apt install clang lld        # once
python3 tools/update_ai.py --net ../goldberg-deep/net.bin
```

This rebuilds the WebAssembly engine from `deep.c`, packs the network, and updates `index.html` in place.
