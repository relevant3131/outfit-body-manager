// Outfit & Body Manager - Face Swap and Body Swap (faces.cpp): another character's face, or body, on Jason or Lucia.
#pragma once
#include <string>

namespace json { struct Value; }

namespace faces {
void init();                 // once: what was set last time (faces.ini)
int facePage();              // Wardrobe > Face Swap (made once)
int bodyPage();              // Body Shape > Body Swap (made once)
std::string faceSummary();   // the row's value: "Vicki", "" when it's their own
std::string bodySummary();
// Body types and share codes: "face_of" / "body_of" (the person's model name, "" for the character's own) in the shape.
void toShape(json::Value* shape);
void fromShape(const json::Value& shape);  // no such keys (a body type saved before 1.1.0): the face and body stay as they are
void tick(double now);       // UI fiber, every frame: puts a face or body back when the game builds the character again
bool* keepOnLoad();          // Settings: the last swaps come back after the game loads (default on)
void saveSettings();
}  // namespace faces
