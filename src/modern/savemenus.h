#pragma once

// F5 / F9 (SaveMenuKeys=1): the game's own Save / Load window opened through its in-game menu (no saving of our own).
bool OpenSaveWindow(bool load);
void IngameMenuHandled(void* menu);  // (ZWINDOW_IngameMenu::HandleMessage: the pending button pressed)
