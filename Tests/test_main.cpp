// Copyright (C) 2023 Hyunwoo Park
//
// This file is part of qASIO.
//
// qASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// qASIO is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with qASIO.  If not, see <http://www.gnu.org/licenses/>.
//

//
// Created by whyask37 on 2023-12-01.
//

#define CATCH_CONFIG_RUNNER

#include "catch.hpp"
#include "logging/logger.h"

#include <Windows.h>

// Defined by the DLL entry point, which tests don't link.
HINSTANCE g_hInstDLL;

int main(int argc, char **argv) {
    mainlog = std::make_unique<spdlog::logger>("test");
    return Catch::Session().run(argc, argv);
}
