#include "DxLib.h"
#include <clocale>
#include <cstdarg>
#include <cstring>
#include <cstdlib>
#include <map>
#ifdef __SWITCH__
#include <unistd.h> // chdir
#include <switch.h>
#endif

SDL_Joystick* joystick = NULL;

SDL_GameController* controller = NULL;

static SDL_Joystick* joy = NULL;

#ifdef __SWITCH__
static PadState g_pad;
static bool g_padInit = false;
#endif

static SDL_Window* window = NULL;
static SDL_Renderer* renderer = NULL;
static SDL_Texture* screenTex = NULL;

#define SCREEN_W 480
#define SCREEN_H 420

bool sound = true;
static bool joyJumpHeld = false;
static bool ex = false;

std::map<int, bool> keysHeld;
void deinit();

// compute the aspect-preserving destination rectangle (letterbox) inside the window so the 480x420 image is never stretched.
static SDL_Rect computeDestRect(int winW, int winH)
{
    SDL_Rect d;
    float scale = (float)winW / SCREEN_W;
    if ((float)winH / SCREEN_H < scale)
		scale = (float)winH / SCREEN_H;
    d.w = (int)(SCREEN_W * scale);
    d.h = (int)(SCREEN_H * scale);
    d.x = (winW - d.w) / 2;
    d.y = (winH - d.h) / 2;
    return d;
}

int DxLib_Init()
{
    // the Switch has no ja_JP locale, failure is harmless tho
    setlocale(LC_CTYPE, "ja_JP.UTF-8");

#ifdef __SWITCH__
    if (chdir("romfs:/") != 0)
		chdir("sdmc:/switch/OpenSyobonNX");

    padConfigureInput(1, HidNpadStyleSet_NpadFullCtrl);
    padInitializeAny(&g_pad);
    g_padInit = true;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0)
	{
		fprintf(stderr, "Unable to init SDL: %s\n", SDL_GetError());
		return -1;
    }
#else
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) < 0) {
	fprintf(stderr, "Unable to init SDL: %s\n", SDL_GetError());
	return -1;
    }
#endif

    window = SDL_CreateWindow("Syobon Action (\u3057\u3087\u307c\u3093\u306e\u30a2\u30af\u30b7\u30e7\u30f3)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_SHOWN);
    if (!window)
	{
		fprintf(stderr, "Unable to create window: %s\n", SDL_GetError());
		SDL_Quit();
		return -1;
    }

    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer)
		renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer)
	{
		fprintf(stderr, "Unable to create renderer: %s\n", SDL_GetError());
		SDL_DestroyWindow(window);
		SDL_Quit();
		return -1;
    }

    // software surface the whole game draws onto
    screen = SDL_CreateRGBSurfaceWithFormat(0, SCREEN_W, SCREEN_H, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!screen)
	{
		fprintf(stderr, "Unable to create screen surface: %s\n", SDL_GetError());
		return -1;
    }

    screenTex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
    if (!screenTex)
	{
		fprintf(stderr, "Unable to create screen texture: %s\n", SDL_GetError());
		return -1;
    }

    if (IMG_Init(IMG_INIT_PNG) != IMG_INIT_PNG)
	{
		fprintf(stderr, "Unable to init SDL_img: %s\n", IMG_GetError());
		return -1;
    }

    // initialize font
    if (TTF_Init() == -1)
	{
		fprintf(stderr, "Unable to init SDL_ttf: %s\n", TTF_GetError());
		return -1;
    }

    // audio rate, audio format, audio channels and audio buffers
#define AUDIO_CHANNELS 2
    if (sound && Mix_OpenAudio(22050, AUDIO_S16SYS, AUDIO_CHANNELS, 1024))
	{
		fprintf(stderr, "Unable to init SDL_mixer: %s\n", Mix_GetError());
		sound = false;
    }

#ifndef __SWITCH__
    // open the first controller
    if (SDL_NumJoysticks() > 0)
	{
		controller = SDL_GameControllerOpen(0);
		if (!controller)
			fprintf(stderr, "Warning: no game controller: %s\n", SDL_GetError());
	}
#endif

    for (int i = 0; i < FONT_MAX; i++)
		font[i] = NULL;
    srand((unsigned int)time(NULL));

    return 0;
}

//Main screen
SDL_Surface *screen;

//Fonts
byte fontsize = 0;
TTF_Font *font[FONT_MAX];

//Strings
void SetFontSize(byte size)
{
    fontsize = size;
    if (font[size] == NULL) {
	font[size] = TTF_OpenFont("res/sazanami-gothic.ttf", size);
	if (font[size] == NULL) {
	    printf("Unable to load font: %s\n", TTF_GetError());
	    exit(1);
	}
    }
}

byte fontType = DX_FONTTYPE_NORMAL;
void ChangeFontType(byte type)
{
    fontType = type;
}

void DrawString(int a, int b, const char *x, Uint32 c)
{
    SDL_Color color = { (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, 255 };
    SDL_Surface *rendered = TTF_RenderUTF8_Solid(font[fontsize], x, color);
    if (!rendered)
		return;
    if (fontType == DX_FONTTYPE_EDGE)
	{
		SDL_Color blk = { 0, 0, 0, 255 };
		SDL_Surface *shadow = TTF_RenderUTF8_Solid(font[fontsize], x, blk);
		if (shadow)
		{
			DrawGraphZ(a - 1, b - 1, shadow);
			DrawGraphZ(a, b - 1, shadow);
			DrawGraphZ(a + 1, b - 1, shadow);
			DrawGraphZ(a - 1, b, shadow);
			DrawGraphZ(a + 1, b, shadow);
			DrawGraphZ(a - 1, b + 1, shadow);
			DrawGraphZ(a, b + 1, shadow);
			DrawGraphZ(a + 1, b + 1, shadow);
			SDL_FreeSurface(shadow);
		}
    }
    DrawGraphZ(a, b, rendered);
    SDL_FreeSurface(rendered);
}

void DrawFormatString(int a, int b, Uint32 color, const char *str, ...)
{
    va_list args;
    char *newstr = new char[strlen(str) + 16];
    va_start(args, str);
    vsprintf(newstr, str, args);
    va_end(args);
    DrawString(a, b, newstr, color);
    delete[] newstr;
}

#ifdef __SWITCH__

// read the controller directly through libnx and mirror the buttons onto the keyboard keys the game already checks
static void readSwitchPad()
{
    if (!g_padInit)
		return;

    padUpdate(&g_pad);
    u64 held = padGetButtons(&g_pad);

    joyJumpHeld = (held & HidNpadButton_A) ? true : false;
    keysHeld[SDLK_z] = joyJumpHeld;
    keysHeld[SDLK_SPACE] = (held & (HidNpadButton_B | HidNpadButton_X | HidNpadButton_L | HidNpadButton_R)) ? true : false;
    keysHeld[SDLK_F1] = (held & HidNpadButton_Y) ? true : false;
    keysHeld[SDLK_RETURN] = (held & HidNpadButton_Plus) ? true : false;
    keysHeld[SDLK_ESCAPE] = (held & HidNpadButton_Minus) ? true : false;

    keysHeld[SDLK_LEFT] = (held & (HidNpadButton_Left | HidNpadButton_StickLLeft)) ? true : false;
    keysHeld[SDLK_RIGHT] = (held & (HidNpadButton_Right | HidNpadButton_StickLRight)) ? true : false;
    keysHeld[SDLK_UP] = (held & (HidNpadButton_Up | HidNpadButton_StickLUp)) ? true : false;
    keysHeld[SDLK_DOWN] = (held & (HidNpadButton_Down | HidNpadButton_StickLDown)) ? true : false;

    HidAnalogStickState s = padGetStickPos(&g_pad, 0);
    const s32 dead = 8000;
    if (s.x < -dead)
		keysHeld[SDLK_LEFT] = true;
    if (s.x > dead) 
		keysHeld[SDLK_RIGHT] = true;
    if (s.y < -dead)
		keysHeld[SDLK_UP] = true;
    if (s.y > dead)
		keysHeld[SDLK_DOWN] = true;
}

static void pollController()
{
    readSwitchPad();
}
#else

// open a controller if one is present but not yet open
static void openControllerIfNeeded()
{
    if (controller || joy)
		return;
    if (SDL_NumJoysticks() <= 0)
		return;

    controller = SDL_GameControllerOpen(0);
    if (!controller)
		joy = SDL_JoystickOpen(0);
}

// poll the controller directly every frame and mirror its state onto the keyboard keys the game already checks
static void pollController()
{
    openControllerIfNeeded();

    const Sint16 dead = 8000;

    if (controller)
	{
		joyJumpHeld = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_A) ? true : false;
		keysHeld[SDLK_z] = joyJumpHeld;
		keysHeld[SDLK_SPACE] =
			SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_B) ||
			SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_X) ||
			SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) ||
			SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
		keysHeld[SDLK_F1] = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_Y);
		keysHeld[SDLK_RETURN] = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_START);
		keysHeld[SDLK_ESCAPE] = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_BACK);
		keysHeld[SDLK_LEFT] = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
		keysHeld[SDLK_RIGHT] = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
		keysHeld[SDLK_UP] = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_UP);
		keysHeld[SDLK_DOWN] = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_DOWN);

		Sint16 lx = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTX);
		Sint16 ly = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTY);
		if (lx < -dead)
			keysHeld[SDLK_LEFT] = true;
		if (lx > dead)
			keysHeld[SDLK_RIGHT] = true;
		if (ly < -dead)
			keysHeld[SDLK_UP] = true;
		if (ly > dead)
			keysHeld[SDLK_DOWN] = true;
    }
	else if (joy)
	{
		joyJumpHeld = SDL_JoystickGetButton(joy, 0) ? true : false;
		keysHeld[SDLK_z] = joyJumpHeld;
		keysHeld[SDLK_SPACE] = SDL_JoystickGetButton(joy, 2) ||	// X
			SDL_JoystickGetButton(joy, 10) ||		// L
			SDL_JoystickGetButton(joy, 11);		// R
		keysHeld[SDLK_F1] = SDL_JoystickGetButton(joy, 3);	// Y
		keysHeld[SDLK_RETURN] = SDL_JoystickGetButton(joy, 7);	// Plus
		keysHeld[SDLK_ESCAPE] = SDL_JoystickGetButton(joy, 4);	// Minus
		keysHeld[SDLK_LEFT] = SDL_JoystickGetButton(joy, 17);
		keysHeld[SDLK_RIGHT] = SDL_JoystickGetButton(joy, 16);
		keysHeld[SDLK_UP] = SDL_JoystickGetButton(joy, 15);
		keysHeld[SDLK_DOWN] = SDL_JoystickGetButton(joy, 14);

		Sint16 lx = SDL_JoystickGetAxis(joy, 0);
		Sint16 ly = SDL_JoystickGetAxis(joy, 1);
		if (lx < -dead)
			keysHeld[SDLK_LEFT] = true;
		if (lx > dead)
			keysHeld[SDLK_RIGHT] = true;
		if (ly < -dead)
			keysHeld[SDLK_UP] = true;
		if (ly > dead)
			keysHeld[SDLK_DOWN] = true;
    }
}
#endif

void UpdateKeys()
{
    SDL_Event event;
    while (SDL_PollEvent(&event))
	{
		switch (event.type)
		{
			case SDL_KEYDOWN:
				keysHeld[event.key.keysym.sym] = true;
				break;
			case SDL_KEYUP:
				keysHeld[event.key.keysym.sym] = false;
				break;
			case SDL_QUIT:
				ex = true;
				break;
		}
    }

    pollController();
}

byte ProcessMessage()
{
    return ex;
}

byte CheckHitKey(int key)
{
    if (key == SDLK_z && keysHeld[SDLK_SEMICOLON])
	return true;
    return keysHeld[key];
}

byte JoyJump()
{
    return joyJumpHeld;
}

byte WaitKey()
{
	#ifdef __SWITCH__
	if (!g_padInit)
		return 0;
	// wait for the previous button to be released first
	do
	{
		readSwitchPad();
		SDL_Delay(16);
	} while (padGetButtons(&g_pad) != 0);
	
	// then wait for a fresh press
	for (;;)
	{
		readSwitchPad();
		if (padGetButtons(&g_pad) != 0)
			break;
		SDL_Delay(16);
	}
	while (padGetButtons(&g_pad) != 0)
	{
		readSwitchPad();
		SDL_Delay(16);
	}

	return SDLK_z;
	#else
    SDL_Event event;
    while (true)
	{
		while (SDL_PollEvent(&event))
		{
			if (event.type == SDL_KEYDOWN)
				return (byte)event.key.keysym.sym;
			if (event.type == SDL_CONTROLLERBUTTONDOWN)
			{
				switch (event.cbutton.button)
				{
					case SDL_CONTROLLER_BUTTON_A:
						return SDLK_z;
					case SDL_CONTROLLER_BUTTON_START:
						return SDLK_RETURN;
					case SDL_CONTROLLER_BUTTON_B:
						return SDLK_ESCAPE;
					default:
						break;
				}
			}
			if (event.type == SDL_QUIT)
			{
				ex = true;
				return 0;
			}
		}
		SDL_Delay(10);
    }
#endif
}

void DrawGraphZ(int a, int b, SDL_Surface * mx)
{
    if (mx)
	{
		SDL_Rect offset;
		offset.x = a;
		offset.y = b;
		SDL_BlitSurface(mx, NULL, screen, &offset);
    }
}

void DrawTurnGraphZ(int a, int b, SDL_Surface * mx)
{
    if (mx)
	{
		SDL_Rect offset;
		offset.x = a;
		offset.y = b;

		SDL_Surface *flipped = zoomSurface(mx, -1, 1, 0);
		if (flipped)
		{
			SDL_SetColorKey(flipped, 1, SDL_MapRGB(flipped->format, 9 * 16 + 9, 255, 255));
			SDL_BlitSurface(flipped, NULL, screen, &offset);
			SDL_FreeSurface(flipped);
		}
    }
}

void DrawVertTurnGraph(int a, int b, SDL_Surface * mx)
{
    if (mx)
	{
		SDL_Rect offset;
		offset.x = a - mx->w / 2;
		offset.y = b - mx->h / 2;

		SDL_Surface *flipped = rotozoomSurface(mx, 180, 1, 0);
		if (flipped)
		{
			SDL_SetColorKey(flipped, 1, SDL_MapRGB(flipped->format, 9 * 16 + 9, 255, 255));
			SDL_BlitSurface(flipped, NULL, screen, &offset);
			SDL_FreeSurface(flipped);
		}
    }
}

SDL_Surface *DerivationGraph(int srcx, int srcy, int width, int height, SDL_Surface * src)
{
    SDL_Surface *img = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!img)
		return NULL;

    SDL_Rect offset;
    offset.x = srcx;
    offset.y = srcy;
    offset.w = width;
    offset.h = height;

    SDL_BlitSurface(src, &offset, img, NULL);
    SDL_SetColorKey(img, 1, SDL_MapRGB(img->format, 9 * 16 + 9, 255, 255));
    return img;
}

//Noticably different than the original
SDL_Surface *LoadGraph(const char *filename)
{
    SDL_Surface *image = IMG_Load(filename);

    if (image)
	return image;
    fprintf(stderr, "Error: Unable to load %s: %s\n", filename, IMG_GetError());
    exit(1);
}

void PlaySoundMem(Mix_Chunk* s, int l)
{
    if (sound && s)
		Mix_PlayChannel(-1, s, l);
}

Mix_Chunk* LoadSoundMem(const char* f)
{
    if (!sound)
		return NULL;

    Mix_Chunk* s = Mix_LoadWAV(f);
    if (s)
	return s;
    fprintf(stderr, "Error: Unable to load sound %s: %s\n", f, Mix_GetError());
    return NULL;
}

Mix_Music* LoadMusicMem(const char* f)
{
    if (!sound)
		return NULL;

    Mix_Music* m = Mix_LoadMUS(f);
    if (m)
	return m;
    fprintf(stderr, "Error: Unable to load music %s: %s\n", f, Mix_GetError());
    return NULL;
}

// upload the software framebuffer and present it
void ScreenFlip()
{
    if (!screen || !screenTex || !renderer)
		return;

    SDL_UpdateTexture(screenTex, NULL, screen->pixels, screen->pitch);

    int ww, wh;
    SDL_GetWindowSize(window, &ww, &wh);
    SDL_Rect dest = computeDestRect(ww, wh);

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, screenTex, NULL, &dest);
    SDL_RenderPresent(renderer);
}

static inline void putPixel(SDL_Surface *s, int x, int y, Uint32 c)
{
    if (x < 0 || y < 0 || x >= s->w || y >= s->h)
		return;
    Uint32 *row = (Uint32 *)((Uint8 *)s->pixels + (size_t)y * s->pitch);
    row[x] = c;
}

void DxSetPixel(SDL_Surface *s, int x, int y, Uint32 c)
{
    putPixel(s, x, y, c);
}

void DxDrawLine(SDL_Surface *s, int x0, int y0, int x1, int y1, Uint32 c)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) 
	{
		putPixel(s, x0, y0, c);
		if (x0 == x1 && y0 == y1)
			break;
		int e2 = 2 * err;
		if (e2 >= dy)
		{
			err += dy;
			x0 += sx;
		}
		if (e2 <= dx)
		{
			err += dx;
			y0 += sy;
		}
	}
}

void DxDrawRect(SDL_Surface *s, int x, int y, int w, int h, Uint32 c)
{
    // clip to the surface so huge rectangles dont iterate over billions of offscreen pixels
    int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
    if (x1 < 0 || y1 < 0 || x0 > s->w || y0 > s->h)
		return;
    if (x0 < 0)
		x0 = 0;
    if (y0 < 0)
		y0 = 0;
    if (x1 > s->w)
		x1 = s->w;
    if (y1 > s->h)
		y1 = s->h;
    DxDrawLine(s, x0, y0, x1 - 1, y0, c);
    DxDrawLine(s, x0, y1 - 1, x1 - 1, y1 - 1, c);
    DxDrawLine(s, x0, y0, x0, y1 - 1, c);
    DxDrawLine(s, x1 - 1, y0, x1 - 1, y1 - 1, c);
}

void DxFillRect(SDL_Surface *s, int x, int y, int w, int h, Uint32 c)
{
    int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
    if (x1 < 0 || y1 < 0 || x0 > s->w || y0 > s->h)
		return;
    if (x0 < 0)
		x0 = 0;
    if (y0 < 0)
		y0 = 0;
    if (x1 > s->w)
		x1 = s->w;
    if (y1 > s->h)
		y1 = s->h;
    for (int j = y0; j < y1; j++)
	for (int i = x0; i < x1; i++)
	    putPixel(s, i, j, c);
}

void DxDrawEllipse(SDL_Surface *s, int cx, int cy, int rx, int ry, Uint32 c)
{
    if (rx <= 0 || ry <= 0)
		return;
    //Fully off-screen? Nothing to draw.
    if (cx + rx < 0 || cx - rx > s->w || cy + ry < 0 || cy - ry > s->h)
		return;
    long rx2 = (long)rx * rx, ry2 = (long)ry * ry;
    int x = 0, y = ry;
    long px = 0, py = 2 * rx2 * y;
    DxSetPixel(s, cx, cy + y, c);
    DxSetPixel(s, cx, cy - y, c);
    long p = ry2 - rx2 * ry + rx2 / 4;
    while (px < py)
	{
		x++;
		px += 2 * ry2;
		if (p < 0)
			p += ry2 + px;
		else
		{
			y--;
			py -= 2 * rx2;
			p += ry2 + px - py;
		}
		DxSetPixel(s, cx + x, cy + y, c);
		DxSetPixel(s, cx - x, cy + y, c);
		DxSetPixel(s, cx + x, cy - y, c);
		DxSetPixel(s, cx - x, cy - y, c);
    }

    p = ry2 * (x + 1) * (x + 1) + rx2 * (y - 1) * (y - 1) - rx2 * ry2;

    while (y > 0)
	{
		y--;
		py -= 2 * rx2;
		if (p > 0)
			p += rx2 - py;
		else
		{
			x++;
			px += 2 * ry2;
			p += rx2 - py + px;
		}
		DxSetPixel(s, cx + x, cy + y, c);
		DxSetPixel(s, cx - x, cy + y, c);
		DxSetPixel(s, cx + x, cy - y, c);
		DxSetPixel(s, cx - x, cy - y, c);
    }
}

void DxFillEllipse(SDL_Surface *s, int cx, int cy, int rx, int ry, Uint32 c)
{
    if (rx <= 0 || ry <= 0)
		return;
    if (cx + rx < 0 || cx - rx > s->w || cy + ry < 0 || cy - ry > s->h)
		return;
    for (int dy = -ry; dy <= ry; dy++)
	{
		int yy = cy + dy;
		if (yy < 0 || yy >= s->h)
			continue;
		double t = (double)dy / ry;
		double dx = rx * sqrt(1.0 - t * t);
		int x0 = cx - (int)dx;
		int x1 = cx + (int)dx;
		if (x0 < 0)
			x0 = 0;
		if (x1 > s->w)
			x1 = s->w;
		for (int x = x0; x < x1; x++)
			putPixel(s, x, yy, c);
    }
}

void DxLib_ShutdownVideo()
{
    if (controller)
		SDL_GameControllerClose(controller);
    if (joy)
		SDL_JoystickClose(joy);
    controller = NULL;
    joy = NULL;
    if (screenTex)
		SDL_DestroyTexture(screenTex);
    if (renderer)
		SDL_DestroyRenderer(renderer);
    if (window)
		SDL_DestroyWindow(window);
    if (screen)
		SDL_FreeSurface(screen);
    screenTex = NULL;
    renderer = NULL;
    window = NULL;
    screen = NULL;
}