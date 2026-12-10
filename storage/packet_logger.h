#pragma once

#include <stdbool.h>
#include <stddef.h>

bool packet_logger_append(const char* message, size_t size);
