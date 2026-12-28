package org.opengothic.app;

import java.io.File;

/** An installed game: copied files, own savegames and optionally a mod to start. */
final class Game {
  final String id;
  final String name;
  final String mod; // ini file in the System folder, or empty
  final File   files;
  final File   saves;

  Game(String id, String name, String mod, File files, File saves) {
    this.id    = id;
    this.name  = name;
    this.mod   = mod;
    this.files = files;
    this.saves = saves;
    }
  }
