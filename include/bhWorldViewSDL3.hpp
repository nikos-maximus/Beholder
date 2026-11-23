#ifndef BH_WORLD_VIEW_SDL3_HPP
#define BH_WORLD_VIEW_SDL3_HPP

struct SDL_Window;

namespace bhWorldViewSDL3
{
  bool Init();
  void Destroy();
  bool Draw(SDL_Window* wnd);
}

#endif
