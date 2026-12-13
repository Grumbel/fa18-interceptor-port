// SPDX-FileCopyrightText: Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "render/flight.hpp"
#include "render/gl_scene.hpp"

#include <SDL.h>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>

namespace {
constexpr int width = 1280, height = 720;

bool draw(const terrain::Terrain& terrain, const render::Frame& frame, const char* path) {
  render::GlScene scene;
  std::string error;
  if (!scene.init(SDL_GL_GetProcAddress, error)) {
    std::cerr << error << '\n';
    return false;
  }
  scene.set_terrain(terrain);
  // Standard daytime flight palette, independent of Amiga scanout.
  uint32_t palette[16]{};
  palette[4] = 0x115511;
  palette[5] = 0x444477;
  palette[6] = 0x003366;
  scene.begin(width, height);
  scene.draw_scene(frame, palette, {0, 0, width, height});
  std::vector<uint8_t> rgb;
  if (!scene.read_window(rgb, width, height)) return false;
  std::ofstream file(path, std::ios::binary);
  file << "P6\n" << width << ' ' << height << "\n255\n";
  file.write(reinterpret_cast<const char*>(rgb.data()), std::streamsize(rgb.size()));
  file.close();
  return bool(file);
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 5) {
    std::cerr << "usage: fa18-view TERRAIN FLIGHT FRAME OUTPUT.ppm\n";
    return 2;
  }
  char* end = nullptr;
  const double time = std::strtod(argv[3], &end);
  std::ifstream log(argv[2]), map(argv[1]);
  render::Frame frame;
  if (end == argv[3] || *end || !render::sample_flight(log, time, frame)) {
    std::cerr << "invalid flight log or unavailable frame " << argv[3] << '\n';
    return 1;
  }
  terrain::Terrain terrain;
  if (!render::read_terrain(map, terrain)) {
    std::cerr << "invalid terrain file " << argv[1] << '\n';
    return 1;
  }
  frame.widen = float(width) / (height * 4.f / 3.f);
  const auto& eye = frame.camera;
  std::cerr << std::setprecision(12) << "eye " << eye.x << ' ' << eye.y << ' ' << eye.z << '\n';
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    std::cerr << SDL_GetError() << '\n';
    return 1;
  }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  SDL_Window* window = SDL_CreateWindow("Flight view", 0, 0, width, height,
                                         SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
  SDL_GLContext context = window ? SDL_GL_CreateContext(window) : nullptr;
  if (!context) std::cerr << SDL_GetError() << '\n';
  const bool ok = context && draw(terrain, frame, argv[4]);
  if (context) SDL_GL_DeleteContext(context);
  if (window) SDL_DestroyWindow(window);
  SDL_Quit();
  if (!ok) std::cerr << "cannot render " << argv[4] << '\n';
  return ok ? 0 : 1;
}
