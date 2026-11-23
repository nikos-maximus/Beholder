//#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_render.h>
#include "bhWorldViewSDL3.hpp"

namespace bhWorldViewSDL3
{
  SDL_Surface* g_surface { nullptr };
  
  bool Init()
  {
    g_surface = SDL_CreateSurface(800, 600, SDL_PIXELFORMAT_RGBA8888);
    Uint32 col = 0xFF0000FF;
    SDL_FillSurfaceRect(g_surface, nullptr, col); //TODO: Error check?
    return g_surface != nullptr;
  }
  
  void Destroy()
  {
    SDL_DestroySurface(g_surface);
  }
  
  bool Draw(SDL_Window* wnd)
  {
    SDL_Rect r = { 50,50,400,300 };
    return SDL_BlitSurface(g_surface, &r, SDL_GetWindowSurface(wnd), nullptr);
  }
}
