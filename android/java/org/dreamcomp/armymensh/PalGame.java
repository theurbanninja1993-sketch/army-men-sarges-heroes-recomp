package org.dreamcomp.armymensh;

// Keep the two overlapping translations and their native registries in
// separate processes. SDL uses the last library as the SDL_main provider.
public final class PalGame extends Game {
    @Override protected String[] getLibraries() {
        return new String[] { "SDL3", "main_pal" };
    }
}
