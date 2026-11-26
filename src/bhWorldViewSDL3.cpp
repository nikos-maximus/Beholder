//#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_render.h>
#include "bhPlatform.hpp"
#include "bhWorldViewSDL3.hpp"

namespace bhWorldViewSDL3
{
  SDL_Texture* viewTarget { nullptr };
  SDL_Texture* tileSet { nullptr };
  
  bool Init(SDL_Renderer* renderer)
  {
    viewTarget = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 800, 600);
    if (viewTarget)
    {
      SDL_SetRenderTarget(renderer, viewTarget);
      SDL_SetRenderDrawColor(renderer, 255, 0, 0, SDL_ALPHA_OPAQUE);
      SDL_RenderClear(renderer);
      SDL_SetRenderTarget(renderer, nullptr);
    }
    
    tileSet = SDL_LoadTexture(renderer, bhPlatform::CreateResourcePath(bhPlatform::ResourceType::IMAGE, "MapTileFree.png"));
    
    return viewTarget != nullptr;
  }
  
  void Destroy()
  {
    SDL_DestroyTexture(tileSet);
    SDL_DestroyTexture(viewTarget);
  }
  
  bool Draw(SDL_Renderer* renderer)
  {
    SDL_FRect sr = { 0.0f, 0.0f, 400.0f, 300.0f };
    SDL_FRect dr = { 50.0f, 50.0f, sr.w, sr.h };
  
    SDL_SetRenderTarget(renderer, viewTarget);
    SDL_RenderTexture(renderer, tileSet, &sr, &dr);
    SDL_SetRenderTarget(renderer, nullptr);
    
    return SDL_RenderTexture(renderer, viewTarget, &sr, &dr);
  }
}
