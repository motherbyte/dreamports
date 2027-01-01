/*
 * The part of SDL3 the launcher's window uses (host/sdl3.c, host/sdl3_canvas.c), for a browser: the same names, numbers
 * and meanings as SDL 3.4's own, done by sdl.c beside it and by the page (page.js). The launcher's window is then the
 * same code in a browser as on a computer. Something more of SDL3 used there is to be added here.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_WEB_SDL_H
#define DREAMPORTS_LAUNCHER_WEB_SDL_H

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SDLCALL
#define SDL_VERSION_ATLEAST(a, b, c) ((a) < 3 || ((a) == 3 && (b) <= 4))

#define SDL_AUDIO_F32 0x8120u
#define SDL_BLENDMODE_ADD 0x2u
#define SDL_BLENDMODE_BLEND 0x1u
#define SDL_BLENDMODE_BLEND_PREMULTIPLIED 0x10u
#define SDL_BLENDMODE_NONE 0x0u
#define SDL_BUTTON_LEFT 0x1u
#define SDL_EVENT_DID_ENTER_FOREGROUND 0x106u
#define SDL_EVENT_DROP_BEGIN 0x1002u
#define SDL_EVENT_DROP_COMPLETE 0x1003u
#define SDL_EVENT_DROP_FILE 0x1000u
#define SDL_EVENT_FINGER_CANCELED 0x703u
#define SDL_EVENT_FINGER_DOWN 0x700u
#define SDL_EVENT_FINGER_MOTION 0x702u
#define SDL_EVENT_FINGER_UP 0x701u
#define SDL_EVENT_GAMEPAD_ADDED 0x653u
#define SDL_EVENT_GAMEPAD_AXIS_MOTION 0x650u
#define SDL_EVENT_GAMEPAD_BUTTON_DOWN 0x651u
#define SDL_EVENT_GAMEPAD_REMOVED 0x654u
#define SDL_EVENT_KEY_DOWN 0x300u
#define SDL_EVENT_KEY_UP 0x301u
#define SDL_EVENT_MOUSE_BUTTON_DOWN 0x401u
#define SDL_EVENT_MOUSE_BUTTON_UP 0x402u
#define SDL_EVENT_MOUSE_MOTION 0x400u
#define SDL_EVENT_MOUSE_WHEEL 0x403u
#define SDL_EVENT_QUIT 0x100u
#define SDL_EVENT_RENDER_DEVICE_RESET 0x2001u
#define SDL_EVENT_RENDER_TARGETS_RESET 0x2000u
#define SDL_EVENT_SYSTEM_THEME_CHANGED 0x108u
#define SDL_EVENT_TERMINATING 0x101u
#define SDL_EVENT_TEXT_INPUT 0x303u
#define SDL_EVENT_WILL_ENTER_BACKGROUND 0x103u
#define SDL_EVENT_WINDOW_DISPLAY_CHANGED 0x213u
#define SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED 0x214u
#define SDL_EVENT_WINDOW_ENTER_FULLSCREEN 0x217u
#define SDL_EVENT_WINDOW_EXPOSED 0x204u
#define SDL_EVENT_WINDOW_FOCUS_GAINED 0x20eu
#define SDL_EVENT_WINDOW_FOCUS_LOST 0x20fu
#define SDL_EVENT_WINDOW_LEAVE_FULLSCREEN 0x218u
#define SDL_EVENT_WINDOW_MAXIMIZED 0x20au
#define SDL_EVENT_WINDOW_MOVED 0x205u
#define SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED 0x207u
#define SDL_EVENT_WINDOW_RESIZED 0x206u
#define SDL_EVENT_WINDOW_RESTORED 0x20bu
#define SDL_FLIP_VERTICAL 0x2u
#define SDL_GAMEPAD_AXIS_LEFT_TRIGGER 0x4u
#define SDL_GAMEPAD_AXIS_LEFTX 0x0u
#define SDL_GAMEPAD_AXIS_LEFTY 0x1u
#define SDL_GAMEPAD_AXIS_RIGHT_TRIGGER 0x5u
#define SDL_GAMEPAD_AXIS_RIGHTX 0x2u
#define SDL_GAMEPAD_AXIS_RIGHTY 0x3u
#define SDL_GAMEPAD_BUTTON_BACK 0x4u
#define SDL_GAMEPAD_BUTTON_DPAD_DOWN 0xcu
#define SDL_GAMEPAD_BUTTON_DPAD_LEFT 0xdu
#define SDL_GAMEPAD_BUTTON_DPAD_RIGHT 0xeu
#define SDL_GAMEPAD_BUTTON_DPAD_UP 0xbu
#define SDL_GAMEPAD_BUTTON_EAST 0x1u
#define SDL_GAMEPAD_BUTTON_GUIDE 0x5u
#define SDL_GAMEPAD_BUTTON_LEFT_SHOULDER 0x9u
#define SDL_GAMEPAD_BUTTON_LEFT_STICK 0x7u
#define SDL_GAMEPAD_BUTTON_NORTH 0x3u
#define SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER 0xau
#define SDL_GAMEPAD_BUTTON_RIGHT_STICK 0x8u
#define SDL_GAMEPAD_BUTTON_SOUTH 0x0u
#define SDL_GAMEPAD_BUTTON_START 0x6u
#define SDL_GAMEPAD_BUTTON_WEST 0x2u
#define SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT 0x8u
#define SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR 0xau
#define SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT 0x9u
#define SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO 0x7u
#define SDL_GAMEPAD_TYPE_PS3 0x4u
#define SDL_GAMEPAD_TYPE_PS4 0x5u
#define SDL_GAMEPAD_TYPE_PS5 0x6u
#define SDL_INIT_AUDIO 0x10u
#define SDL_INIT_GAMEPAD 0x2000u
#define SDL_INIT_HAPTIC 0x1000u
#define SDL_INIT_VIDEO 0x20u
#define SDL_KMOD_ALT 0x300u
#define SDL_KMOD_CTRL 0xc0u
#define SDL_KMOD_GUI 0xc00u
#define SDL_KMOD_LALT 0x100u
#define SDL_KMOD_RALT 0x200u
#define SDL_KMOD_SHIFT 0x3u
#define SDL_LOGICAL_PRESENTATION_DISABLED 0x0u
#define SDL_LOGICAL_PRESENTATION_INTEGER_SCALE 0x4u
#define SDL_LOGICAL_PRESENTATION_LETTERBOX 0x2u
#define SDL_LOGICAL_PRESENTATION_STRETCH 0x1u
#define SDL_PIXELFORMAT_RGBA32 0x16762004u
#define SDL_SCALEMODE_LINEAR 0x1u
#define SDL_SCALEMODE_NEAREST 0x0u
#define SDL_SCALEMODE_PIXELART 0x2u
#define SDL_SCANCODE_0 0x27u
#define SDL_SCANCODE_1 0x1eu
#define SDL_SCANCODE_2 0x1fu
#define SDL_SCANCODE_3 0x20u
#define SDL_SCANCODE_4 0x21u
#define SDL_SCANCODE_5 0x22u
#define SDL_SCANCODE_6 0x23u
#define SDL_SCANCODE_7 0x24u
#define SDL_SCANCODE_8 0x25u
#define SDL_SCANCODE_9 0x26u
#define SDL_SCANCODE_A 0x4u
#define SDL_SCANCODE_APOSTROPHE 0x34u
#define SDL_SCANCODE_B 0x5u
#define SDL_SCANCODE_BACKSLASH 0x31u
#define SDL_SCANCODE_BACKSPACE 0x2au
#define SDL_SCANCODE_C 0x6u
#define SDL_SCANCODE_COMMA 0x36u
#define SDL_SCANCODE_D 0x7u
#define SDL_SCANCODE_DELETE 0x4cu
#define SDL_SCANCODE_DOWN 0x51u
#define SDL_SCANCODE_E 0x8u
#define SDL_SCANCODE_END 0x4du
#define SDL_SCANCODE_EQUALS 0x2eu
#define SDL_SCANCODE_ESCAPE 0x29u
#define SDL_SCANCODE_F 0x9u
#define SDL_SCANCODE_F1 0x3au
#define SDL_SCANCODE_F10 0x43u
#define SDL_SCANCODE_F11 0x44u
#define SDL_SCANCODE_F12 0x45u
#define SDL_SCANCODE_F2 0x3bu
#define SDL_SCANCODE_F3 0x3cu
#define SDL_SCANCODE_F4 0x3du
#define SDL_SCANCODE_F5 0x3eu
#define SDL_SCANCODE_F6 0x3fu
#define SDL_SCANCODE_F7 0x40u
#define SDL_SCANCODE_F8 0x41u
#define SDL_SCANCODE_F9 0x42u
#define SDL_SCANCODE_G 0xau
#define SDL_SCANCODE_GRAVE 0x35u
#define SDL_SCANCODE_H 0xbu
#define SDL_SCANCODE_HOME 0x4au
#define SDL_SCANCODE_I 0xcu
#define SDL_SCANCODE_J 0xdu
#define SDL_SCANCODE_K 0xeu
#define SDL_SCANCODE_KP_0 0x62u
#define SDL_SCANCODE_KP_1 0x59u
#define SDL_SCANCODE_KP_2 0x5au
#define SDL_SCANCODE_KP_3 0x5bu
#define SDL_SCANCODE_KP_4 0x5cu
#define SDL_SCANCODE_KP_5 0x5du
#define SDL_SCANCODE_KP_6 0x5eu
#define SDL_SCANCODE_KP_7 0x5fu
#define SDL_SCANCODE_KP_8 0x60u
#define SDL_SCANCODE_KP_9 0x61u
#define SDL_SCANCODE_KP_ENTER 0x58u
#define SDL_SCANCODE_L 0xfu
#define SDL_SCANCODE_LALT 0xe2u
#define SDL_SCANCODE_LCTRL 0xe0u
#define SDL_SCANCODE_LEFT 0x50u
#define SDL_SCANCODE_LEFTBRACKET 0x2fu
#define SDL_SCANCODE_LSHIFT 0xe1u
#define SDL_SCANCODE_M 0x10u
#define SDL_SCANCODE_MINUS 0x2du
#define SDL_SCANCODE_N 0x11u
#define SDL_SCANCODE_O 0x12u
#define SDL_SCANCODE_P 0x13u
#define SDL_SCANCODE_PAGEDOWN 0x4eu
#define SDL_SCANCODE_PAGEUP 0x4bu
#define SDL_SCANCODE_PERIOD 0x37u
#define SDL_SCANCODE_Q 0x14u
#define SDL_SCANCODE_R 0x15u
#define SDL_SCANCODE_RALT 0xe6u
#define SDL_SCANCODE_RCTRL 0xe4u
#define SDL_SCANCODE_RETURN 0x28u
#define SDL_SCANCODE_RIGHT 0x4fu
#define SDL_SCANCODE_RIGHTBRACKET 0x30u
#define SDL_SCANCODE_RSHIFT 0xe5u
#define SDL_SCANCODE_S 0x16u
#define SDL_SCANCODE_SEMICOLON 0x33u
#define SDL_SCANCODE_SLASH 0x38u
#define SDL_SCANCODE_SPACE 0x2cu
#define SDL_SCANCODE_T 0x17u
#define SDL_SCANCODE_TAB 0x2bu
#define SDL_SCANCODE_U 0x18u
#define SDL_SCANCODE_UNKNOWN 0x0u
#define SDL_SCANCODE_UP 0x52u
#define SDL_SCANCODE_V 0x19u
#define SDL_SCANCODE_W 0x1au
#define SDL_SCANCODE_X 0x1bu
#define SDL_SCANCODE_Y 0x1cu
#define SDL_SCANCODE_Z 0x1du
#define SDL_SYSTEM_THEME_DARK 0x2u
#define SDL_SYSTEM_THEME_LIGHT 0x1u
#define SDL_SYSTEM_THEME_UNKNOWN 0x0u
#define SDL_TEXTUREACCESS_STATIC 0x0u
#define SDL_TEXTUREACCESS_STREAMING 0x1u
#define SDL_TEXTUREACCESS_TARGET 0x2u
#define SDL_WINDOW_FULLSCREEN 0x1u
#define SDL_WINDOW_HIDDEN 0x8u
#define SDL_WINDOW_HIGH_PIXEL_DENSITY 0x2000u
#define SDL_WINDOW_MAXIMIZED 0x80u
#define SDL_WINDOW_MINIMIZED 0x40u
#define SDL_WINDOWPOS_UNDEFINED 0x1fff0000u
#define SDL_WINDOW_RESIZABLE 0x20u

#define SDL_SCANCODE_UNKNOWN 0
#define SDLK_ESCAPE 0x1Bu
#define SDLK_F8 0x40000041u
#define SDLK_F9 0x40000042u
#define SDLK_F10 0x40000043u
#define SDL_SCANCODE_COUNT 512
#define SDL_BUTTON_LMASK 1u
#define SDL_MOUSE_TOUCHID ((SDL_TouchID)-1)
#define SDL_TOUCH_MOUSEID ((SDL_MouseID)-1)
#define SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK 0xFFFFFFFFu
#define SDL_SOFTWARE_RENDERER "software"
#define SDL_HINT_VIDEO_ALLOW_SCREENSAVER "SDL_VIDEO_ALLOW_SCREENSAVER"
#define SDL_WINDOWPOS_CENTERED_DISPLAY(x) (0x2FFF0000u | (x))

#define SDL_PROP_WINDOW_CREATE_TITLE_STRING "title"
#define SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER "width"
#define SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER "height"
#define SDL_PROP_WINDOW_CREATE_X_NUMBER "x"
#define SDL_PROP_WINDOW_CREATE_Y_NUMBER "y"
#define SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER "flags"
#define SDL_PROP_RENDERER_CREATE_NAME_STRING "name"
#define SDL_PROP_RENDERER_CREATE_WINDOW_POINTER "window"
#define SDL_PROP_RENDERER_CREATE_GPU_SHADERS_SPIRV_BOOLEAN "spirv"
#define SDL_PROP_RENDERER_CREATE_GPU_SHADERS_MSL_BOOLEAN "msl"
#define SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER "access"
#define SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER "format"
#define SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER "width"
#define SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER "height"
#define SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER "gpu"
#define SDL_PROP_TEXTURE_CREATE_OPENGLES2_TEXTURE_NUMBER "gles2"

typedef int64_t Sint64;
typedef int16_t Sint16;
typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef uint64_t Uint64;
typedef uint32_t SDL_WindowID, SDL_DisplayID, SDL_JoystickID, SDL_HapticID, SDL_MouseID, SDL_KeyboardID, SDL_PropertiesID;
typedef uint64_t SDL_TouchID, SDL_FingerID;
typedef uint64_t SDL_WindowFlags;
typedef uint32_t SDL_MouseButtonFlags, SDL_InitFlags, SDL_Keycode, SDL_BlendMode, SDL_PixelFormat, SDL_AudioFormat;
typedef uint16_t SDL_Keymod;
typedef int SDL_Scancode, SDL_ScaleMode, SDL_TextureAccess, SDL_RendererLogicalPresentation, SDL_SystemTheme,
  SDL_GamepadType, SDL_GamepadButton, SDL_GamepadAxis, SDL_FlipMode;
typedef void (*SDL_FunctionPointer)(void);

typedef struct SDL_Window SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture SDL_Texture;
typedef struct SDL_AudioStream SDL_AudioStream;
typedef struct SDL_Gamepad SDL_Gamepad;
typedef struct SDL_Haptic SDL_Haptic;
typedef struct SDL_Mutex SDL_Mutex;
typedef struct SDL_GPUDevice SDL_GPUDevice;
typedef struct SDL_GPUTexture SDL_GPUTexture;

typedef struct SDL_Point { int x, y; } SDL_Point;
typedef struct SDL_FPoint { float x, y; } SDL_FPoint;
typedef struct SDL_Rect { int x, y, w, h; } SDL_Rect;
typedef struct SDL_FRect { float x, y, w, h; } SDL_FRect;
typedef struct SDL_FColor { float r, g, b, a; } SDL_FColor;
typedef struct SDL_Vertex { SDL_FPoint position; SDL_FColor color; SDL_FPoint tex_coord; } SDL_Vertex;
typedef struct SDL_Surface { uint32_t flags; SDL_PixelFormat format; int w, h, pitch; void *pixels; } SDL_Surface;
typedef struct SDL_AudioSpec { SDL_AudioFormat format; int channels, freq; } SDL_AudioSpec;
typedef struct SDL_DisplayMode { SDL_DisplayID displayID; int w, h; float pixel_density, refresh_rate; } SDL_DisplayMode;
typedef struct SDL_DialogFileFilter { const char *name, *pattern; } SDL_DialogFileFilter;

typedef struct SDL_KeyboardEvent {
  uint32_t type; uint64_t timestamp; SDL_KeyboardID which; SDL_Scancode scancode; SDL_Keycode key; SDL_Keymod mod;
  bool down, repeat;
} SDL_KeyboardEvent;
typedef union SDL_Event {
  uint32_t type;
  struct { uint32_t type; uint64_t timestamp; } common;
  struct { uint32_t type; uint64_t timestamp; SDL_WindowID windowID; int data1, data2; } window;
  SDL_KeyboardEvent key;
  struct { uint32_t type; uint64_t timestamp; const char *text; } text;
  struct { uint32_t type; uint64_t timestamp; SDL_MouseID which; SDL_MouseButtonFlags state; float x, y, xrel, yrel; } motion;
  struct { uint32_t type; uint64_t timestamp; SDL_MouseID which; Uint8 button; bool down; float x, y; } button;
  struct { uint32_t type; uint64_t timestamp; SDL_MouseID which; float x, y; } wheel;
  struct { uint32_t type; uint64_t timestamp; SDL_JoystickID which; } gdevice;
  struct { uint32_t type; uint64_t timestamp; SDL_JoystickID which; Uint8 button; bool down; } gbutton;
  struct { uint32_t type; uint64_t timestamp; SDL_JoystickID which; Uint8 axis; Sint16 value; } gaxis;
  struct { uint32_t type; uint64_t timestamp; SDL_TouchID touchID; SDL_FingerID fingerID; float x, y; } tfinger;
  struct { uint32_t type; uint64_t timestamp; const char *data; } drop;
} SDL_Event;

typedef bool (*SDL_EventFilter)(void *userdata, SDL_Event *event);
typedef void (*SDL_AudioStreamCallback)(void *userdata, SDL_AudioStream *stream, int additional, int total);
typedef void (*SDL_DialogFileCallback)(void *userdata, const char *const *filelist, int filter);

#define SDL_zero(x) memset(&(x), 0, sizeof(x))
#define SDL_free free
#define SDL_sqrt sqrt
#define SDL_fabs fabs
#define SDL_ceil ceil
#define SDL_floor floor
#define SDL_floorf floorf
#define SDL_fabsf fabsf

bool SDL_Init(SDL_InitFlags flags);
bool SDL_InitSubSystem(SDL_InitFlags flags);
void SDL_Quit(void);
const char *SDL_GetError(void);
bool SDL_SetHint(const char *name, const char *value);
const char *SDL_GetCurrentVideoDriver(void);
bool SDL_OpenURL(const char *url);
bool SDL_SetClipboardText(const char *text);
SDL_SystemTheme SDL_GetSystemTheme(void);
bool SDL_EnableScreenSaver(void);
bool SDL_DisableScreenSaver(void);

uint64_t SDL_GetTicks(void);
uint64_t SDL_GetTicksNS(void);
void SDL_DelayPrecise(uint64_t ns);

SDL_Mutex *SDL_CreateMutex(void);
void SDL_DestroyMutex(SDL_Mutex *mutex);
void SDL_LockMutex(SDL_Mutex *mutex);
void SDL_UnlockMutex(SDL_Mutex *mutex);

SDL_PropertiesID SDL_CreateProperties(void);
void SDL_DestroyProperties(SDL_PropertiesID props);
bool SDL_SetNumberProperty(SDL_PropertiesID props, const char *name, Sint64 value);
bool SDL_SetStringProperty(SDL_PropertiesID props, const char *name, const char *value);
bool SDL_SetPointerProperty(SDL_PropertiesID props, const char *name, void *value);
bool SDL_SetBooleanProperty(SDL_PropertiesID props, const char *name, bool value);

SDL_Window *SDL_CreateWindowWithProperties(SDL_PropertiesID props);
void SDL_DestroyWindow(SDL_Window *window);
SDL_WindowID SDL_GetWindowID(SDL_Window *window);
SDL_WindowFlags SDL_GetWindowFlags(SDL_Window *window);
bool SDL_GetWindowSize(SDL_Window *window, int *w, int *h);
bool SDL_GetWindowSizeInPixels(SDL_Window *window, int *w, int *h);
bool SDL_GetWindowPosition(SDL_Window *window, int *x, int *y);
bool SDL_GetWindowSafeArea(SDL_Window *window, SDL_Rect *rect);
float SDL_GetWindowDisplayScale(SDL_Window *window);
bool SDL_SetWindowSize(SDL_Window *window, int w, int h);
bool SDL_SetWindowTitle(SDL_Window *window, const char *title);
bool SDL_SetWindowFullscreen(SDL_Window *window, bool fullscreen);
bool SDL_ShowWindow(SDL_Window *window);

SDL_DisplayID SDL_GetPrimaryDisplay(void);
SDL_DisplayID *SDL_GetDisplays(int *count);
SDL_DisplayID SDL_GetDisplayForWindow(SDL_Window *window);
SDL_DisplayID SDL_GetDisplayForPoint(const SDL_Point *point);
const char *SDL_GetDisplayName(SDL_DisplayID id);
bool SDL_GetDisplayUsableBounds(SDL_DisplayID id, SDL_Rect *rect);
float SDL_GetDisplayContentScale(SDL_DisplayID id);
const SDL_DisplayMode *SDL_GetCurrentDisplayMode(SDL_DisplayID id);

SDL_Renderer *SDL_CreateRenderer(SDL_Window *window, const char *name);
SDL_Renderer *SDL_CreateRendererWithProperties(SDL_PropertiesID props);
void SDL_DestroyRenderer(SDL_Renderer *renderer);
const char *SDL_GetRendererName(SDL_Renderer *renderer);
SDL_GPUDevice *SDL_GetGPURendererDevice(SDL_Renderer *renderer);
bool SDL_SetRenderVSync(SDL_Renderer *renderer, int vsync);
bool SDL_SetRenderTarget(SDL_Renderer *renderer, SDL_Texture *texture);
bool SDL_SetRenderLogicalPresentation(SDL_Renderer *renderer, int w, int h, SDL_RendererLogicalPresentation mode);
bool SDL_GetRenderLogicalPresentationRect(SDL_Renderer *renderer, SDL_FRect *rect);
bool SDL_RenderCoordinatesFromWindow(SDL_Renderer *renderer, float wx, float wy, float *x, float *y);
bool SDL_SetRenderDrawColor(SDL_Renderer *renderer, Uint8 r, Uint8 g, Uint8 b, Uint8 a);
bool SDL_SetRenderDrawBlendMode(SDL_Renderer *renderer, SDL_BlendMode mode);
bool SDL_RenderClear(SDL_Renderer *renderer);
bool SDL_RenderPresent(SDL_Renderer *renderer);
bool SDL_RenderTexture(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_FRect *src, const SDL_FRect *dst);
bool SDL_RenderTextureRotated(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_FRect *src, const SDL_FRect *dst,
                              double angle, const SDL_FPoint *center, SDL_FlipMode flip);
bool SDL_RenderGeometry(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Vertex *vertices, int count,
                        const int *indices, int index_count);
SDL_Surface *SDL_RenderReadPixels(SDL_Renderer *renderer, const SDL_Rect *rect);
SDL_Surface *SDL_ConvertSurface(SDL_Surface *surface, SDL_PixelFormat format);
void SDL_DestroySurface(SDL_Surface *surface);

SDL_FunctionPointer SDL_GL_GetProcAddress(const char *name);
void *SDL_GL_GetCurrentContext(void);

SDL_Texture *SDL_CreateTexture(SDL_Renderer *renderer, SDL_PixelFormat format, SDL_TextureAccess access, int w, int h);
SDL_Texture *SDL_CreateTextureWithProperties(SDL_Renderer *renderer, SDL_PropertiesID props);
void SDL_DestroyTexture(SDL_Texture *texture);
bool SDL_UpdateTexture(SDL_Texture *texture, const SDL_Rect *rect, const void *pixels, int pitch);
bool SDL_SetTextureBlendMode(SDL_Texture *texture, SDL_BlendMode mode);
bool SDL_GetTextureBlendMode(SDL_Texture *texture, SDL_BlendMode *mode);
bool SDL_SetTextureScaleMode(SDL_Texture *texture, SDL_ScaleMode mode);
bool SDL_SetTextureAlphaMod(SDL_Texture *texture, Uint8 alpha);
bool SDL_GetTextureAlphaMod(SDL_Texture *texture, Uint8 *alpha);
bool SDL_SetTextureColorMod(SDL_Texture *texture, Uint8 r, Uint8 g, Uint8 b);

bool SDL_PollEvent(SDL_Event *event);
bool SDL_PushEvent(SDL_Event *event);
bool SDL_WaitEventTimeout(SDL_Event *event, int timeout_ms);
bool SDL_AddEventWatch(SDL_EventFilter filter, void *userdata);
void SDL_RemoveEventWatch(SDL_EventFilter filter, void *userdata);
const bool *SDL_GetKeyboardState(int *count);
SDL_MouseButtonFlags SDL_GetMouseState(float *x, float *y);
bool SDL_ShowCursor(void);
bool SDL_HideCursor(void);
bool SDL_StartTextInput(SDL_Window *window);
bool SDL_StopTextInput(SDL_Window *window);

SDL_JoystickID *SDL_GetGamepads(int *count);
SDL_Gamepad *SDL_OpenGamepad(SDL_JoystickID id);
void SDL_CloseGamepad(SDL_Gamepad *pad);
const char *SDL_GetGamepadName(SDL_Gamepad *pad);
SDL_GamepadType SDL_GetGamepadType(SDL_Gamepad *pad);
bool SDL_SetGamepadPlayerIndex(SDL_Gamepad *pad, int index);
bool SDL_GetGamepadButton(SDL_Gamepad *pad, SDL_GamepadButton button);
Sint16 SDL_GetGamepadAxis(SDL_Gamepad *pad, SDL_GamepadAxis axis);
bool SDL_RumbleGamepad(SDL_Gamepad *pad, Uint16 low, Uint16 high, Uint32 ms);
SDL_HapticID *SDL_GetHaptics(int *count);
const char *SDL_GetHapticNameForID(SDL_HapticID id);
SDL_Haptic *SDL_OpenHaptic(SDL_HapticID id);
void SDL_CloseHaptic(SDL_Haptic *haptic);
bool SDL_InitHapticRumble(SDL_Haptic *haptic);
bool SDL_PlayHapticRumble(SDL_Haptic *haptic, float strength, Uint32 ms);

bool SDL_GetAudioDeviceFormat(uint32_t device, SDL_AudioSpec *spec, int *frames);
SDL_AudioStream *SDL_OpenAudioDeviceStream(uint32_t device, const SDL_AudioSpec *spec, SDL_AudioStreamCallback callback, void *userdata);
bool SDL_PutAudioStreamData(SDL_AudioStream *stream, const void *data, int bytes);
bool SDL_PauseAudioStreamDevice(SDL_AudioStream *stream);
bool SDL_ResumeAudioStreamDevice(SDL_AudioStream *stream);
void SDL_DestroyAudioStream(SDL_AudioStream *stream);

void SDL_ShowOpenFileDialog(SDL_DialogFileCallback callback, void *userdata, SDL_Window *window,
                            const SDL_DialogFileFilter *filters, int count, const char *location, bool many);
void SDL_ShowOpenFolderDialog(SDL_DialogFileCallback callback, void *userdata, SDL_Window *window, const char *location, bool many);
void SDL_ShowSaveFileDialog(SDL_DialogFileCallback callback, void *userdata, SDL_Window *window,
                            const SDL_DialogFileFilter *filters, int count, const char *location);

#endif
