#include <SDL3/SDL_render.h>
#include "bhPlatform.hpp"
#include "bhWorldViewSDL3.hpp"

namespace bhWorldViewSDL3
{
  SDL_Texture* viewTarget { nullptr };
  SDL_Texture* wallSet { nullptr };
  SDL_Texture* floor { nullptr };
  
  bool Init(SDL_Renderer* renderer)
  {
    viewTarget = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 800, 450);
    if (viewTarget)
    {
      SDL_SetRenderTarget(renderer, viewTarget);
      SDL_SetRenderDrawColor(renderer, 255, 0, 0, SDL_ALPHA_OPAQUE);
      SDL_RenderClear(renderer);
      SDL_SetRenderTarget(renderer, nullptr);
    }
    
    wallSet = SDL_LoadTexture(renderer, bhPlatform::CreateResourcePath(bhPlatform::ResourceType::IMAGE, "GWALL1V-2x.png"));
    floor = SDL_LoadTexture(renderer, bhPlatform::CreateResourcePath(bhPlatform::ResourceType::IMAGE, "GFLOORV-2x.png"));
    
    return viewTarget != nullptr;
  }
  
  void Destroy()
  {
    SDL_DestroyTexture(floor);
    SDL_DestroyTexture(wallSet);
    SDL_DestroyTexture(viewTarget);
  }
  
  bool Draw(SDL_Renderer* renderer)
  {
    SDL_FRect sr = { 0.0f, 0.0f, 50.0f, 240.0f };
    SDL_FRect dr = { 50.0f, 50.0f, sr.w, sr.h };
  
    SDL_SetRenderTarget(renderer, viewTarget);

    sr = { 0.0f, 0.0f, 350.0f, 240.0f };
    SDL_RenderTexture(renderer, floor, &sr, nullptr);
    
    sr = { 0.0f, 0.0f, 48.0f, 240.0f };
    dr = { 0.0f, 0.0f, 100, 450 };
    SDL_RenderTexture(renderer, wallSet, &sr, &dr);
    

    SDL_SetRenderTarget(renderer, nullptr);
    //SDL_FPoint tl = { 50.0f, 0.0f };
    //SDL_FPoint tr = { 0.0f, 50.0f };
    //SDL_FPoint bl = { 0.0f, 100.0f };
    
    SDL_FRect ddr = { 20.0f, 20.0f, 800.0f, 450.0f };
    return SDL_RenderTexture(renderer, viewTarget, nullptr, &ddr);
  }
}
