#pragma once

#include "../flip_lora.h"

#include <gui/gui.h>
#include <input/input.h>

void flip_lora_draw_callback(Canvas* canvas, void* context);

void flip_lora_input_callback(InputEvent* event, void* context);
