#pragma once

#include <cstdint>
#include <string>
#include <SDL3/SDL.h>

inline constexpr std::uint32_t storySeed=123545;

static constexpr int PIXEL_SIZE = 4;

inline constexpr int MAP_WIDTH = 1920;
inline constexpr int MAP_HEIGHT = 1080;

// About 40% of the previous 1832 x 1832 playable area.
constexpr int TILE_SIZE = 1159;
constexpr int TILE_CHUNK_SIZE = 32;

constexpr int TILE_WIDTH = 64;
constexpr int TILE_HEIGHT = 32;

enum class Biome : std::uint8_t {
	DEEP_WATER, SHALLOW_WATER, SAND, GRASS, FOREST, DIRT, ROCK, SNOW
};

inline int idx(const int x, const int y) {
	return y * MAP_WIDTH + x;
}

static constexpr float uiScale =
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
	2.2f;
#else
		1.0f;
#endif

inline std::string getAssetPath(const std::string& relativePath) {
	static std::string prefPath = "";
	static std::string basePath = "";

	// Initialize writable preference directory (patch folder)
	if (prefPath.empty()) {
		char* pPath = SDL_GetPrefPath("Jochengehtab", "FarmingGame");
		if (pPath) {
			prefPath = pPath;
			SDL_free(pPath); // SDL_GetPrefPath returns allocated memory; must be freed
		}
	}

	// Initialize read-only bundled directory (default assets)
	if (basePath.empty()) {
		const char* bPath = SDL_GetBasePath();
		if (bPath) {
			basePath = bPath;
		} else {
			basePath = "./";
		}
	}

	// Look in the writable preference folder first
	std::string hotLoadedPath = prefPath + relativePath;

	// Passing nullptr to SDL_GetPathInfo checks for file existence
	if (SDL_GetPathInfo(hotLoadedPath.c_str(), nullptr)) {
		return hotLoadedPath; // Use the hot-loaded/patched asset!
	}

	// Default Fallback
	return basePath + relativePath;
}

[[nodiscard]] inline bool inBounds(const int x, const int y) {
	return x >= 0 && y >= 0 && x < MAP_WIDTH && y < MAP_HEIGHT;
}

struct Color {
	std::uint8_t r;
	std::uint8_t g;
	std::uint8_t b;
	std::uint8_t a;
};

inline constexpr SDL_Color DEEP_WATER{8, 18, 48, 255};
inline constexpr SDL_Color SHALLOW_WATER{26, 92, 168, 255};
inline constexpr SDL_Color SAND{206, 196, 140, 255};
inline constexpr SDL_Color GRASS{62, 140, 60, 255};
inline constexpr SDL_Color FOREST{30, 92, 40, 255};
inline constexpr SDL_Color DIRT{140, 92, 42, 255};
inline constexpr SDL_Color ROCK{110, 110, 110, 255};
inline constexpr SDL_Color SNOW{230, 230, 230, 255};

// Noise controls
constexpr double frequency = 4.5; // lower => bigger landmasses
constexpr int octaves = 5;
constexpr double persistence = 0.5;

// Sea level (0..1)
constexpr double seaLevel = 0.44;

// Optional: shift distribution since pixel-art maps often look better with more landmass contrast
constexpr double gammaOffset = 1.15;
