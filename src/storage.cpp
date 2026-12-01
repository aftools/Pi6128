/*
 * This file is part of the Pi464 project.
 *
 * Copyright (C) 2026 Ivan Vettori
 *
 * This file is the author's original work and is released
 * under the GNU General Public License v3.0.
 * You may redistribute and/or modify it under the terms of the GPLv3.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty
 * of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GPLv3 license for more details.
 */
#include "storage.h"

// Single, actual definition of the global storage state variable
// Active storage: shared by all compilation units that
// include storage.h (il .ino, dsk.cpp, ecc.)
StorageBackend activeStorage = StorageBackend::NONE;

char selectedDiskPath[128];  // Path of the selected game