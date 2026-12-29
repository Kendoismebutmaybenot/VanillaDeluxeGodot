#[compute]
#version 450
#define HYBRID
// Depth kind 3 is an intentionally empty native 3D layer, not a background texture.
#include "res://scripts/core/classic/shaders/compose_shared.gdshaderinc"
