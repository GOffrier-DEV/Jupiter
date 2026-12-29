// The brightest blast of the moment, for any module that wants to be lit by it. Filled in by fx::update, valid in every draw. Include this before fx.h if you need it earlier.
#pragma once
namespace fx
{
struct Light { V3 pos; float col[3]; float r2; };   // on a surface: albedo * col * saturate(dot(n, l)) / (distance^2 + r2). col is 0 when nothing burns. Hulls are lit by fx itself
static Light light;
}
