// Interlaced films: the missing lines of every field are made by the GPU with bwdif (bwdif.hlsl). For engine.cpp; a test program uses it with a Direct3D of its own. Everything here runs on the display thread
#pragma once
#include "film.h"
typedef void (*LaceQuad)(float x, float y, float w, float h, float u, float v);
bool laceOpen(D3DDevice* d);                                                // false: something is missing, films play as they are
int laceBytes();                                                            // memory that is taken
void laceShut();                                                            // the GPU has finished with the film's pictures; waits for its own last pass
bool lacePass(const FilmPicture& q, bool bob = false);                                        // before anything of the frame is drawn, on every refresh; works only when the picture or its field changed. false: draw the picture as it is. bob: nothing is made, laceDraw stretches the field's own lines (for comparisons)
void laceDraw(const FilmPicture& q, float x, float y, float w, float h, LaceQuad quad);      // the film's vertex shader and declaration are set
void filmColours(int matrix, int full, float m[3][4]);                      // YCbCr 0..1 to RGB, offset in the last column
