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

bool draw(render::GlScene& scene, const terrain::Terrain& terrain, const render::Frame& frame, const char* path) {
  std::string error;
  if (!scene.init(SDL_GL_GetProcAddress, error)) {
    std::cerr << error << '\n';
    return false;
  }
  scene.set_terrain(terrain);
  // Standard daytime flight palette, independent of Amiga scanout.
  const uint32_t palette[16] = {
    0x000000, 0x880000, 0x888888, 0x111111, 0x115511, 0x444477, 0x003366, 0x444444,
    0x555555, 0xdd9922, 0x666666, 0x003300, 0x333333, 0x777777, 0x777777, 0x333333
  };
  scene.begin(width, height);
  scene.draw_scene(frame, palette, {0, 0, width, height});
  scene.draw_sun_glare(frame, {0, 0, width, height});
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
  const bool chase = argc == 7 && std::string(argv[6]) == "--chase";
  if (argc != 5 && argc != 6 && !chase) {
    std::cerr << "usage: fa18-view TERRAIN FLIGHT FRAME OUTPUT.ppm [SCENERY [--chase]]\n";
    return 2;
  }
  char* end = nullptr;
  const double time = std::strtod(argv[3], &end);
  std::ifstream log(argv[2]), map(argv[1]);
  render::Frame frame;
  if (end == argv[3] || *end || !render::sample_flight(log, time, frame, chase)) {
    std::cerr << "invalid flight log or unavailable frame " << argv[3] << '\n';
    return 1;
  }
  terrain::Terrain terrain;
  if (!render::read_terrain(map, terrain)) {
    std::cerr << "invalid terrain file " << argv[1] << '\n';
    return 1;
  }
  render::GlScene scene;
  if (argc >= 6) {
    std::ifstream scenery(argv[5]);
    if (!scene.read_map_scenery(scenery)) {
      std::cerr << "invalid scenery file " << argv[5] << '\n';
      return 1;
    }
  }
  if (chase && !scene.has_model(frame.objects.back().model)) {
    std::cerr << "player model missing from scenery file\n";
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
  if (scene.needs_depth()) SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  SDL_Window* window = SDL_CreateWindow("Flight view", 0, 0, width, height,
                                         SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
  SDL_GLContext context = window ? SDL_GL_CreateContext(window) : nullptr;
  if (!context) std::cerr << SDL_GetError() << '\n';
  const bool ok = context && draw(scene, terrain, frame, argv[4]);
  if (context) SDL_GL_DeleteContext(context);
  if (window) SDL_DestroyWindow(window);
  SDL_Quit();
  if (!ok) std::cerr << "cannot render " << argv[4] << '\n';
  return ok ? 0 : 1;
}
