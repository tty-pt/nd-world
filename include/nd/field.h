#ifndef ND_FIELD_H
#define ND_FIELD_H

/*
 * nd/field.h — Canonical Continuous Multi-Scale Planetary Field Engine.
 *
 * Pure C, header-only, zero heap allocations in core evaluators.
 * Built on ONE continuous recursive multi-scale heightfield (`chaff_surf_t`
 * from libchaff) with exact integer torus periodicity, analytical gradients,
 * Nyquist scale-space low-pass filtering, C1 monotonic hypsometry, and
 * libcorolla celestial/toroidal climate.
 *
 * Coordinates:
 *   - World coordinates: continuous (wx, wy) in world units (45 wu = 1 m).
 *   - Default planet (b = 16): 10,485,760 x 8,388,608 wu = (5 << 21) x (4 << 21).
 *   - Room lattice (X, Y) maps to tile center:
 *       wx = room_X * room_w + (room_w / 2)
 *       wy = (room_h / 2) - room_Y * room_h
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <ttypt/noise.h>
#include <ttypt/chaff.h>
#if defined(__has_include) && __has_include("../../../libcorolla/include/ttypt/corolla.h")
#include "../../../libcorolla/include/ttypt/corolla.h"
#else
#include <ttypt/corolla.h>
#endif

/* Biome constants mirroring nd/world-types.h enum biome */
#ifndef BIOME_WATER
#define BIOME_WATER                     0
#define BIOME_PERMANENT_ICE             1
#define BIOME_TUNDRA                    2
#define BIOME_TUNDRA2                   3
#define BIOME_TUNDRA3                   4
#define BIOME_TUNDRA4                   5
#define BIOME_ALPINE_MEADOW             3
#define BIOME_MEDITERRANEAN             4
#define BIOME_WETLAND                   5
#define BIOME_COLD_DESERT               6
#define BIOME_SHRUBLAND                 7
#define BIOME_CONIFEROUS_FOREST         8
#define BIOME_BOREAL_FOREST             9
#define BIOME_TEMPERATE_GRASSLAND       10
#define BIOME_WOODLAND                  11
#define BIOME_TEMPERATE_SEASONAL_FOREST 12
#define BIOME_TEMPERATE_RAINFOREST      13
#define BIOME_DESERT                    14
#define BIOME_SAVANNAH                  15
#define BIOME_TROPICAL_SEASONAL_FOREST  16
#define BIOME_TROPICAL_RAINFOREST       17
#define BIOME_VOLCANIC                  18
#define BIOME_MAX                       19
#endif

/* Runtime-parameterized room tile dimensions in world units (default 160 x 128 x 64) */
#define ND_FIELD_DEFAULT_ROOM_W 160
#define ND_FIELD_DEFAULT_ROOM_H 128
#define ND_FIELD_DEFAULT_ROOM_D 64

typedef struct {
	int32_t room_w;
	int32_t room_h;
	int32_t room_d;
} nd_room_geom_t;

static inline nd_room_geom_t *
nd_field_room_geom_state(void)
{
	static nd_room_geom_t s_geom = {
		ND_FIELD_DEFAULT_ROOM_W,
		ND_FIELD_DEFAULT_ROOM_H,
		ND_FIELD_DEFAULT_ROOM_D
	};
	return &s_geom;
}

static inline int32_t nd_field_get_room_w(void) { return nd_field_room_geom_state()->room_w; }
static inline int32_t nd_field_get_room_h(void) { return nd_field_room_geom_state()->room_h; }
static inline int32_t nd_field_get_room_d(void) { return nd_field_room_geom_state()->room_d; }

static inline void
nd_field_set_room_dims(int32_t room_w, int32_t room_h, int32_t room_d)
{
	nd_room_geom_t *g = nd_field_room_geom_state();
	if (room_w >= 16) g->room_w = room_w;
	if (room_h >= 16) g->room_h = room_h;
	if (room_d >= 8)  g->room_d = room_d;
}

static inline void
nd_field_room_center_world(int32_t rx, int32_t ry, int32_t *out_wx, int32_t *out_wy)
{
	int32_t rw = nd_field_get_room_w();
	int32_t rh = nd_field_get_room_h();
	if (out_wx) *out_wx = rx * rw + (rw / 2);
	if (out_wy) *out_wy = (rh / 2) - ry * rh;
}

#define ND_FIELD_ROOM_W (nd_field_get_room_w())
#define ND_FIELD_ROOM_H (nd_field_get_room_h())
#define ND_FIELD_ROOM_D (nd_field_get_room_d())

/* Climate & legacy noise constants */
#define ND_FIELD_NOISE_FOURTH    (NOISE_MAX >> 2)
#define ND_FIELD_TEMP_MIN        ((int16_t)-36)
#define ND_FIELD_TEMP_MAX        ((int16_t)102)
#define ND_FIELD_SOLAR_TEMP_MAX  ((int16_t)115)
#define ND_FIELD_SOLAR_TEMP_SPAN ((int16_t)150)
#define ND_FIELD_DAYTICK_BITS    10
#define ND_FIELD_RAIN_DIV        (NOISE_MAX >> 9)
#define ND_FIELD_RAIN_MAX        (NOISE_MAX / ND_FIELD_RAIN_DIV)

/* ============================================================================
 * Canonical 1:1 Physical Metric Scale (standing lamb = 18 wu = 0.40 m -> 45 wu/m)
 * & Scalable Planetary Lattice (b = 16 default; scales cleanly up to b = 23)
 * ============================================================================ */
#define ND_FIELD_LAMB_HEIGHT_M      0.40f
#define ND_FIELD_LAMB_BODY_WU       18.0f
#define ND_FIELD_WU_PER_METER       45.0f
#define ND_FIELD_METERS_PER_WU      (1.0f / ND_FIELD_WU_PER_METER)

#define ND_FIELD_PLANET_BITS        16
#define ND_FIELD_PLANET_BITS_MIN    16
#define ND_FIELD_PLANET_BITS_MAX    23
#define ND_FIELD_PLANET_ROOM_SPAN   (1 << ND_FIELD_PLANET_BITS)
#define ND_FIELD_HEMISPHERE_SPAN    (ND_FIELD_PLANET_ROOM_SPAN / 2)

#define ND_FIELD_STENCIL_SPAN       4
#define ND_FIELD_FINE_AMP_BUDGET    56
#define ND_FIELD_MAX_ELEV_WU        144000
#define ND_FIELD_GLOBAL_MAX_Z       144200.0f
#define ND_FIELD_COARSE_STEP_WU     256.0f

#define ND_SHADE_NEUTRAL            256
#define ND_SHADE_MIN                0
#define ND_SHADE_MAX                ((ND_SHADE_NEUTRAL * 2) - 1)

typedef struct {
	uint8_t  planet_bits;        /* log2(rooms per axis): 16 default, up to 23 */
	uint8_t  areole_max_levels;  /* planet_bits + 1 (17 at b=16, 24 at b=23) */
	uint8_t  _pad[2];
	uint32_t rooms_per_axis;     /* 1u << planet_bits */
	int64_t  world_w_wu;         /* rooms_per_axis * room_w */
	int64_t  world_h_wu;         /* rooms_per_axis * room_h */
	float    wu_per_meter;       /* 45.0f (lamb 18 wu = 0.40 m) */
	float    max_relief_m;       /* target max mountain relief in meters */
	int32_t  max_elev_wu;        /* int32_t target elevation cap in wu */
	int32_t  min_elev_wu;        /* int32_t bathymetric trench floor in wu */
	float    torus_R_wu;         /* major radius scaled with 2^(planet_bits - 16) */
	float    torus_r0_wu;        /* minor radius scaled with 2^(planet_bits - 16) */
	float    snowline_base_wu;   /* metric temperate snowline reference in wu */
	float    cloud_lcl_wu;       /* metric cumulus lifting condensation level in wu */
} nd_planet_scale_t;

static inline nd_planet_scale_t
nd_planet_scale_for_bits(uint8_t bits, int32_t room_w, int32_t room_h)
{
	if (bits < ND_FIELD_PLANET_BITS_MIN) bits = ND_FIELD_PLANET_BITS_MIN;
	if (bits > ND_FIELD_PLANET_BITS_MAX) bits = ND_FIELD_PLANET_BITS_MAX;
	if (room_w < 16) room_w = ND_FIELD_DEFAULT_ROOM_W;
	if (room_h < 16) room_h = ND_FIELD_DEFAULT_ROOM_H;

	nd_planet_scale_t s;
	memset(&s, 0, sizeof(s));
	s.planet_bits       = bits;
	s.areole_max_levels = (uint8_t)(bits + 1u);
	s.rooms_per_axis    = 1u << bits;
	s.world_w_wu        = (int64_t)s.rooms_per_axis * (int64_t)room_w;
	s.world_h_wu        = (int64_t)s.rooms_per_axis * (int64_t)room_h;
	s.wu_per_meter      = ND_FIELD_WU_PER_METER;

	float relief_m, snow_m, cloud_lcl_m;
	if (bits <= 16u)      { relief_m = 3200.0f; snow_m = 2100.0f; cloud_lcl_m = 1000.0f; }
	else if (bits == 17u) { relief_m = 3800.0f; snow_m = 2400.0f; cloud_lcl_m = 1150.0f; }
	else if (bits == 18u) { relief_m = 4600.0f; snow_m = 2800.0f; cloud_lcl_m = 1300.0f; }
	else if (bits == 19u) { relief_m = 5500.0f; snow_m = 3200.0f; cloud_lcl_m = 1450.0f; }
	else if (bits == 20u) { relief_m = 6600.0f; snow_m = 3600.0f; cloud_lcl_m = 1600.0f; }
	else if (bits == 21u) { relief_m = 7700.0f; snow_m = 4000.0f; cloud_lcl_m = 1600.0f; }
	else                  { relief_m = 8850.0f; snow_m = 4400.0f; cloud_lcl_m = 1600.0f; }

	float depth_m      = 3200.0f + (relief_m - 3200.0f) * (2800.0f / 5650.0f);
	s.max_relief_m     = relief_m;
	s.max_elev_wu      = (int32_t)(relief_m * s.wu_per_meter + 0.5f);
	s.min_elev_wu      = -(int32_t)(depth_m * s.wu_per_meter + 0.5f);
	float scale_mul    = (float)(1u << (bits - ND_FIELD_PLANET_BITS_MIN));
	s.torus_R_wu       = 2000000.0f * scale_mul;
	s.torus_r0_wu      = 1335000.0f * scale_mul;
	s.snowline_base_wu = snow_m * s.wu_per_meter;
	s.cloud_lcl_wu     = cloud_lcl_m * s.wu_per_meter;
	return s;
}

typedef struct {
	uint8_t  planet_bits;
	uint32_t epoch;
} nd_field_planet_state_t;

static inline nd_field_planet_state_t *
nd_field_planet_state(void)
{
	static nd_field_planet_state_t s_planet = { ND_FIELD_PLANET_BITS, 1u };
	return &s_planet;
}

static inline uint8_t
nd_field_get_planet_bits(void)
{
	return nd_field_planet_state()->planet_bits;
}

static inline uint32_t
nd_field_get_planet_epoch(void)
{
	return nd_field_planet_state()->epoch;
}

static inline void
nd_field_set_planet_bits(uint8_t bits)
{
	if (bits < ND_FIELD_PLANET_BITS_MIN) bits = ND_FIELD_PLANET_BITS_MIN;
	if (bits > ND_FIELD_PLANET_BITS_MAX) bits = ND_FIELD_PLANET_BITS_MAX;
	nd_field_planet_state_t *st = nd_field_planet_state();
	if (st->planet_bits != bits) {
		st->planet_bits = bits;
		st->epoch++;
		if (st->epoch == 0u) st->epoch = 1u;
	}
}

static inline nd_planet_scale_t
nd_field_get_planet_scale(void)
{
	return nd_planet_scale_for_bits(nd_field_get_planet_bits(),
	                                nd_field_get_room_w(),
	                                nd_field_get_room_h());
}

static inline int32_t nd_field_active_max_elev_wu(void) { return nd_field_get_planet_scale().max_elev_wu; }
static inline int32_t nd_field_active_min_elev_wu(void) { return nd_field_get_planet_scale().min_elev_wu; }
static inline float   nd_field_active_global_max_z(void) { return (float)nd_field_active_max_elev_wu() + 200.0f; }

static inline int16_t
nd_field_clamp_i16(int32_t v)
{
	if (v > 32767) return 32767;
	if (v < -32768) return -32768;
	return (int16_t)v;
}

static inline uint32_t
nd_field_isqrt32(uint32_t x)
{
	uint32_t res = 0u;
	uint32_t bit = 1u << 30;
	while (bit > x) bit >>= 2;
	while (bit != 0u) {
		if (x >= res + bit) {
			x -= res + bit;
			res = (res >> 1) + bit;
		} else {
			res >>= 1;
		}
		bit >>= 2;
	}
	return res;
}

#ifndef ND_XXH32_U32_DEFINED
#define ND_XXH32_U32_DEFINED 1
static inline uint32_t
nd_xxh32_u32(uint32_t val, uint32_t seed)
{
	uint32_t h32 = seed + 0x165667B1u + 4u;
	h32 += val * 0xC2B2AE3Du;
	h32 = ((h32 << 17) | (h32 >> 15)) * 0x27D4EB2Fu;
	h32 ^= h32 >> 15;
	h32 *= 0x85EBCA77u;
	h32 ^= h32 >> 13;
	h32 *= 0xC2B2AE3Du;
	h32 ^= h32 >> 16;
	return h32;
}
#endif

static inline int32_t
nd_field_wrap_room_coord(int32_t r, uint8_t bits)
{
	uint32_t span = 1u << bits;
	uint32_t half = span >> 1;
	uint32_t u = ((uint32_t)r + half) & (span - 1u);
	return (int32_t)u - (int32_t)half;
}

static inline int64_t
nd_field_fdiv64(int64_t a, int64_t b)
{
	int64_t d = a / b;
	int64_t r = a - d * b;
	if (r < 0) d--;
	return d;
}

static inline void
nd_field_world_to_room_q16(int32_t wx, int32_t wy, int32_t *rx_q16, int32_t *ry_q16)
{
	int32_t rw = nd_field_get_room_w();
	int32_t rh = nd_field_get_room_h();
	int64_t ox = (int64_t)(wx - (rw / 2)) * 65536LL;
	int64_t oy = (int64_t)((rh / 2) - wy) * 65536LL;
	if (rx_q16) *rx_q16 = (int32_t)nd_field_fdiv64(ox, rw);
	if (ry_q16) *ry_q16 = (int32_t)nd_field_fdiv64(oy, rh);
}

/* Climate primitives */
static inline uint32_t
nd_field_water_noise(uint16_t obits)
{
	return (((obits >> 2) + 2) & 3) * ND_FIELD_NOISE_FOURTH;
}

static inline int16_t
nd_field_water_level(uint16_t obits)
{
	uint32_t w = nd_field_water_noise(obits);
	return (int16_t)((int64_t)w * 200 / NOISE_MAX - 100);
}

static inline uint32_t
nd_field_sun_dist(uint16_t obits)
{
	return ((obits + 1) & 3);
}

/* Legacy C1-continuous asymptotic peak ceiling & discrete bimodal hypsometry helper
 * (retained for unit-test backward compatibility; continuous pipeline uses nd_field_hypsometry_f). */
static inline int32_t
nd_field_soft_cap_elev(int32_t tot, int32_t max_e)
{
	int32_t knee = (max_e * 3) >> 2;
	if (tot <= knee)
		return tot;
	int64_t head = (int64_t)(max_e - knee);
	int64_t over = (int64_t)(tot - knee);
	if (head <= 0)
		return max_e;
	int32_t out = knee + (int32_t)((head * over) / (head + over));
	return (out > max_e) ? max_e : out;
}

static inline int32_t
nd_field_bimodal_hypsometry(int32_t elev)
{
	if (elev < 0) {
		if (elev > -12)
			return elev;
		if (elev >= -36) {
			int32_t d1 = -elev - 12;
			return -(12 + d1 * 18 + d1 * d1 * 8);
		}
		int32_t min_mag = -nd_field_active_min_elev_wu();
		if (min_mag < 144000) min_mag = 144000;
		int32_t d2 = -elev - 36;
		int64_t deep = 5052LL + (int64_t)d2 * 402LL + (int64_t)d2 * (int64_t)d2 * 8LL;
		if (deep > (int64_t)min_mag) deep = (int64_t)min_mag;
		return -(int32_t)deep;
	} else {
		if (elev <= 8)
			return (elev * 12) / 8;
		else if (elev <= 25)
			return 12 + ((elev - 8) * 18) / 10;
		else {
			int32_t max_e = nd_field_active_max_elev_wu();
			int32_t m = elev - 25;
			int64_t peak = 43LL + ((int64_t)m * 22LL) / 10LL + ((int64_t)m * (int64_t)m * 12LL) / 100LL;
			if (peak > (int64_t)max_e) peak = (int64_t)max_e;
			return (int32_t)peak;
		}
	}
}

/* ============================================================================
 * Pure-integer Q15 Toroidal Geometry & Celestial Ephemeris (libcorolla)
 * ============================================================================ */
static inline int32_t
nd_field_cos_q15(uint16_t turn)
{
	uint32_t d = (turn > 32768u) ? (65536u - (uint32_t)turn) : (uint32_t)turn;
	int neg = (d > 16384u);
	uint32_t u = neg ? (32768u - d) : d;
	uint32_t t_q15 = u << 1;
	uint32_t t2 = (t_q15 * t_q15) >> 15;
	uint32_t t4 = (t2 * t2) >> 15;
	uint32_t poly = 32768u - ((7658u * t2) >> 15) + ((626u * t4) >> 15);
	int32_t c = (int32_t)(((32768u - t2) * poly) >> 15);
	return neg ? -c : c;
}

static inline int32_t
nd_field_sin_q15(uint16_t turn)
{
	return nd_field_cos_q15((uint16_t)(turn - 16384u));
}

static inline void
nd_field_torus_normal_q15(int16_t pos_x, int16_t pos_y,
                          int32_t *nx_q15, int32_t *ny_q15, int32_t *nz_q15)
{
	int32_t cos_phi = nd_field_cos_q15((uint16_t)pos_y);
	int32_t sin_phi = nd_field_sin_q15((uint16_t)pos_y);
	int32_t cos_theta = nd_field_cos_q15((uint16_t)pos_x);
	int32_t sin_theta = nd_field_sin_q15((uint16_t)pos_x);
	if (nx_q15) *nx_q15 = (cos_phi * cos_theta) >> 15;
	if (ny_q15) *ny_q15 = (cos_phi * sin_theta) >> 15;
	if (nz_q15) *nz_q15 = sin_phi;
}

#define ND_FIELD_WORLD0_MAJOR_R    2000000.0
#define ND_FIELD_WORLD0_MINOR_R    1335000.0
#define ND_FIELD_WORLD0_AXIAL_TILT (32.0 * (COROLLA_PI / 180.0))

#define ND_FIELD_MOON_MAJOR_R      800000.0
#define ND_FIELD_MOON_MINOR_R      500000.0
#define ND_FIELD_MOON_AXIAL_TILT   (18.0 * (COROLLA_PI / 180.0))
#define ND_FIELD_MOON_ORBIT_SMA    16500000.0
#define ND_FIELD_MOON_ORBIT_ECC    0.045
#define ND_FIELD_MOON_ORBIT_INC    ((23.43928 + 5.145) * (COROLLA_PI / 180.0))
#define ND_FIELD_MOON_ORBIT_PERIOD 3725.0

static inline void
nd_field_world_body(uint16_t world, corolla_body_t *out)
{
	if (!out) return;
	memset(out, 0, sizeof(*out));
	if (world == 0 || world == 1) {
		out->surf = corolla_torus(ND_FIELD_WORLD0_MAJOR_R, ND_FIELD_WORLD0_MINOR_R);
		out->axial_tilt_rad = ND_FIELD_WORLD0_AXIAL_TILT;
		out->axis_azimuth_rad = 0.0;
		out->spin_period = 3600.0;
		out->spin_phase_0 = 1.20;
		out->orbit.semi_major_axis = 0.0;
		out->orbit.period = 64.0 * 3600.0;
		out->orbit.mean_anomaly_0 = 0.5235987756;
	} else if (world == 2) {
		out->surf = corolla_torus(ND_FIELD_MOON_MAJOR_R, ND_FIELD_MOON_MINOR_R);
		out->axial_tilt_rad = ND_FIELD_MOON_AXIAL_TILT;
		out->axis_azimuth_rad = 0.35;
		out->spin_period = ND_FIELD_MOON_ORBIT_PERIOD;
		out->spin_phase_0 = 0.785398;
		out->orbit.semi_major_axis = ND_FIELD_MOON_ORBIT_SMA;
		out->orbit.eccentricity = ND_FIELD_MOON_ORBIT_ECC;
		out->orbit.inclination_rad = ND_FIELD_MOON_ORBIT_INC;
		out->orbit.lon_asc_node_rad = 0.0;
		out->orbit.arg_periapsis_rad = 0.0;
		out->orbit.mean_anomaly_0 = 0.785398;
		out->orbit.period = ND_FIELD_MOON_ORBIT_PERIOD;
	} else {
		uint32_t h = (uint32_t)world * 0x9E3779B1u;
		double r_maj = 1600000.0 + (double)((h & 0xFFu) * 4000u);
		double r_min = 900000.0  + (double)(((h >> 8) & 0xFFu) * 2000u);
		double spin_mag = 2400.0 + (double)((h >> 12) & 0xFFu) * 16.0;
		out->surf = corolla_torus(r_maj, r_min);
		out->axial_tilt_rad = (15.0 + (double)((h >> 16) & 0x1Fu)) * (COROLLA_PI / 180.0);
		out->axis_azimuth_rad = (double)((h >> 21) & 0x3Fu) * (COROLLA_TWO_PI / 64.0);
		out->spin_period = (h & 0x80000000u) ? -spin_mag : spin_mag;
		out->spin_phase_0 = 0.0;
		out->orbit.semi_major_axis = 20000000.0 + (double)((h & 0xFFu) * 50000u);
		out->orbit.eccentricity = 0.02 + (double)(((h >> 8) & 0x1Fu)) * 0.002;
		out->orbit.inclination_rad = (10.0 + (double)((h >> 16) & 0x1Fu)) * (COROLLA_PI / 180.0);
		out->orbit.mean_anomaly_0 = (double)((h >> 24) & 0xFFu) * (COROLLA_TWO_PI / 256.0);
		out->orbit.period = 7200.0 + (double)((h & 0xFFu) * 60u);
	}
}

typedef struct {
	uint16_t world;
	uint8_t  valid;
	corolla_climate_model_t model;
} nd_field_world_memo_t;

static inline void
nd_field_room_to_corolla_uv(int16_t rx, int16_t ry, double *out_u, double *out_v)
{
	uint16_t ux = (uint16_t)rx;
	uint16_t uy = (uint16_t)((uint16_t)ry + 32768u);
	if (out_u) *out_u = (double)ux / 65536.0;
	if (out_v) *out_v = (double)uy / 65536.0;
}

static inline void
nd_field_world_to_corolla_uv(double wx, double wy, double *out_u, double *out_v)
{
	nd_planet_scale_t ps = nd_field_get_planet_scale();
	double wdim_x = (double)ps.world_w_wu;
	double wdim_y = (double)ps.world_h_wu;
	double u = fmod(wx / wdim_x, 1.0);
	if (u < 0.0) u += 1.0;
	double v = fmod((wy / wdim_y) + 0.5, 1.0);
	if (v < 0.0) v += 1.0;
	if (out_u) *out_u = u;
	if (out_v) *out_v = v;
}

static inline const corolla_climate_model_t *
nd_field_world_climate_model(uint16_t world)
{
	static _CHAFF_TLS nd_field_world_memo_t s_world_memo[16];
	nd_field_world_memo_t *slot = &s_world_memo[world & 15u];
	if (!slot->valid || slot->world != world) {
		corolla_body_t body;
		nd_field_world_body((world == 1) ? 0 : world, &body);
		double spin_dir = (body.spin_period < 0.0) ? -1.0 : 1.0;
		corolla_climate_model_init(&slot->model, &body.surf,
		                           body.axial_tilt_rad, spin_dir,
		                           (double)ND_FIELD_TEMP_MIN,
		                           (double)ND_FIELD_TEMP_MAX,
		                           0.0014,
		                           (double)nd_field_water_level(world),
		                           (double)ND_FIELD_RAIN_MAX,
		                           (uint32_t)world);
		slot->world = world;
		slot->valid = 1;
	}
	return &slot->model;
}

static inline void
nd_field_sun_dir_q15(uint16_t sun_azimuth,
                     int32_t *sx_q15, int32_t *sy_q15, int32_t *sz_q15)
{
	if (sx_q15) *sx_q15 = nd_field_cos_q15(sun_azimuth);
	if (sy_q15) *sy_q15 = nd_field_sin_q15(sun_azimuth);
	if (sz_q15) *sz_q15 = 0;
}

__attribute__((weak, visibility("hidden"))) uint16_t g_nd_field_sun_azimuth = 0;
__attribute__((weak, visibility("hidden"))) uint16_t g_nd_field_season_turn = 0;

static inline uint16_t nd_field_get_sun_azimuth(void) { return g_nd_field_sun_azimuth; }
static inline void     nd_field_set_sun_azimuth(uint16_t az) { g_nd_field_sun_azimuth = az; }
static inline uint16_t nd_field_get_season_turn(void) { return g_nd_field_season_turn; }
static inline void     nd_field_set_season_turn(uint16_t st) { g_nd_field_season_turn = st; }

static inline void
nd_field_corolla_sun_dir(uint16_t world, uint16_t sun_azimuth, uint16_t season_turn,
                         double out_sun_dir[3])
{
	const corolla_climate_model_t *cm = nd_field_world_climate_model(world);
	double tau = COROLLA_TWO_PI * ((double)season_turn / 65536.0);
	double lambda = COROLLA_TWO_PI * ((double)sun_azimuth / 65536.0);
	corolla_sun_dir(cm->axial_tilt_rad, tau, tau - lambda, out_sun_dir);
}

static inline void
nd_field_eval_celestial_ephemeris(uint16_t observer_world, double t_sec,
                                  double out_sun_dir[3],
                                  double out_moon_dir[3],
                                  corolla_pose_t *out_obs_pose,
                                  corolla_pose_t *out_companion_pose)
{
	uint16_t comp_world = (observer_world == 2) ? 1 : 2;
	corolla_body_t obs_body, comp_body, primary_body;
	nd_field_world_body(observer_world, &obs_body);
	nd_field_world_body(comp_world, &comp_body);
	nd_field_world_body(0, &primary_body);

	corolla_pose_t obs_pose, comp_pose;
	corolla_eval_body_pose(&obs_body, NULL, t_sec, &obs_pose);
	corolla_eval_body_pose(&comp_body, NULL, t_sec, &comp_pose);

	if (out_obs_pose) *out_obs_pose = obs_pose;
	if (out_companion_pose) *out_companion_pose = comp_pose;

	if (out_sun_dir) {
		double tau_orbit = COROLLA_TWO_PI * (t_sec / primary_body.orbit.period) + primary_body.orbit.mean_anomaly_0;
		double spin_per = (fabs(obs_body.spin_period) > 1e-9) ? obs_body.spin_period : 3600.0;
		double lambda_sun = COROLLA_TWO_PI * (t_sec / spin_per) + obs_body.spin_phase_0;
		corolla_sun_dir(obs_body.axial_tilt_rad, tau_orbit, tau_orbit - lambda_sun, out_sun_dir);
	}

	if (out_moon_dir) {
		double disp_inertial[3] = {
			comp_pose.center[0] - obs_pose.center[0],
			comp_pose.center[1] - obs_pose.center[1],
			comp_pose.center[2] - obs_pose.center[2]
		};
		double disp_body[3];
		corolla_pose_vec_to_body(&obs_pose, disp_inertial, disp_body);
		double len = sqrt(disp_body[0] * disp_body[0] +
		                  disp_body[1] * disp_body[1] +
		                  disp_body[2] * disp_body[2]);
		if (len > 1e-9) {
			out_moon_dir[0] = disp_body[0] / len;
			out_moon_dir[1] = disp_body[1] / len;
			out_moon_dir[2] = disp_body[2] / len;
		} else {
			out_moon_dir[0] = 1.0;
			out_moon_dir[1] = 0.0;
			out_moon_dir[2] = 0.0;
		}
	}
}

static inline uint16_t
nd_field_sun_azimuth_from_day_tick(uint64_t day_tick_val)
{
	return (uint16_t)((day_tick_val & ((1ULL << ND_FIELD_DAYTICK_BITS) - 1ULL))
	                  << (16 - ND_FIELD_DAYTICK_BITS));
}

#define ND_FIELD_YEARTICK_BITS 16
#define ND_FIELD_SIN_TILT_Q15  17364 /* sin(32.0 deg) * 32768 */

static inline uint16_t
nd_field_season_turn_from_day_tick(uint64_t year_tick_val)
{
	return (uint16_t)((year_tick_val & ((1ULL << ND_FIELD_YEARTICK_BITS) - 1ULL))
	                  << (16 - ND_FIELD_YEARTICK_BITS));
}

static inline void
nd_field_solar_declination_q15(uint16_t season_turn,
                               int32_t *out_sin_delta_q15,
                               int32_t *out_cos_delta_q15)
{
	if (season_turn == 0 || season_turn == 32768u) {
		if (out_sin_delta_q15) *out_sin_delta_q15 = 0;
		if (out_cos_delta_q15) *out_cos_delta_q15 = 32768;
		return;
	}
	int32_t sin_tau = nd_field_sin_q15(season_turn);
	int32_t sin_d = (sin_tau * ND_FIELD_SIN_TILT_Q15) >> 15;
	int32_t s2_q15 = (sin_d * sin_d) >> 15;
	int32_t s4_q15 = (s2_q15 * s2_q15) >> 15;
	int32_t cos_d = 32768 - (s2_q15 >> 1) - (s4_q15 >> 3);
	if (out_sin_delta_q15) *out_sin_delta_q15 = sin_d;
	if (out_cos_delta_q15) *out_cos_delta_q15 = cos_d;
}

static inline int32_t
nd_field_torus_solar_incidence_q15(int16_t pos_x, int16_t pos_y, uint16_t sun_azimuth)
{
	int32_t cos_phi = nd_field_cos_q15((uint16_t)pos_y);
	int32_t cos_theta_rel = nd_field_cos_q15((uint16_t)((uint16_t)pos_x - sun_azimuth));
	int32_t dot_eq_q15 = (cos_phi * cos_theta_rel) >> 15;
	uint16_t season = g_nd_field_season_turn;
	if (season == 0 || season == 32768u)
		return (dot_eq_q15 > 0) ? dot_eq_q15 : 0;

	int32_t sin_d = 0, cos_d = 32768;
	nd_field_solar_declination_q15(season, &sin_d, &cos_d);
	int32_t sin_phi = nd_field_sin_q15((uint16_t)pos_y);
	int32_t dot_q15 = ((dot_eq_q15 * cos_d) >> 15) + ((sin_phi * sin_d) >> 15);
	return (dot_q15 > 0) ? (dot_q15 > 32768 ? 32768 : dot_q15) : 0;
}

static inline int32_t
nd_field_torus_signed_solar_q15(int16_t pos_x, int16_t pos_y, uint16_t sun_azimuth)
{
	int32_t cos_phi = nd_field_cos_q15((uint16_t)pos_y);
	int32_t cos_theta_rel = nd_field_cos_q15((uint16_t)((uint16_t)pos_x - sun_azimuth));
	int32_t dot_eq_q15 = (cos_phi * cos_theta_rel) >> 15;
	uint16_t season = g_nd_field_season_turn;
	int32_t dot_q15 = dot_eq_q15;
	int32_t abs_sin_tau = 0;

	if (season != 0 && season != 32768u) {
		int32_t sin_d = 0, cos_d = 32768;
		nd_field_solar_declination_q15(season, &sin_d, &cos_d);
		int32_t sin_phi = nd_field_sin_q15((uint16_t)pos_y);
		dot_q15 = ((dot_eq_q15 * cos_d) >> 15) + ((sin_phi * sin_d) >> 15);
		int32_t sin_tau = nd_field_sin_q15(season);
		abs_sin_tau = (sin_tau < 0) ? -sin_tau : sin_tau;
	}

	if (cos_phi < 0 && dot_q15 > 0) {
		int32_t inner_q15 = -cos_phi;
		int32_t eclipse_strength_q15 = 32768 - abs_sin_tau;
		int32_t eclipse_loss_q15 = (((inner_q15 * 8192) >> 15) * eclipse_strength_q15) >> 15;
		int32_t atten_q15 = 32768 - eclipse_loss_q15;
		dot_q15 = (dot_q15 * atten_q15) >> 15;
	}
	if (dot_q15 > 32768) dot_q15 = 32768;
	if (dot_q15 < -32768) dot_q15 = -32768;
	return dot_q15;
}

/* Continuous environmental lapse rate from sea level calibrated to snowline_base_wu:
 * Temperate sea-level mean (T_sea = 45) cools by 81 units to ND_FIELD_TEMP_MIN (-36)
 * at elev_rel == snowline_base_wu (zero flat lowland deadzone). */
static inline int32_t
nd_field_lapse_cool(int32_t elev_rel)
{
	if (elev_rel <= 0)
		return 0;
	int32_t snow_wu = (int32_t)nd_field_get_planet_scale().snowline_base_wu;
	if (snow_wu < 3600) snow_wu = 3600;
	int32_t cool = (int32_t)(((int64_t)elev_rel * 81LL) / (int64_t)snow_wu);
	if (cool > 240) cool = 240;
	return cool;
}

/* Continuous sea-level mean annual climate temperature (C1-smooth polar amplification
 * above eq_dist = 10800 / 59.33 deg, matched 1:1 by GPU nd_eval_sea_climate_temp). */
static inline int16_t
nd_field_lat_sea_temp(int16_t pos_y, uint32_t tm)
{
	int32_t abs_ry = abs((int32_t)pos_y);
	int32_t eq_dist = (abs_ry <= 16384) ? abs_ry : (32768 - abs_ry);
	int32_t cos_phi = nd_field_cos_q15((uint16_t)pos_y);
	int32_t lat_insol_q15 = abs(cos_phi);
	int32_t inner_q15 = (cos_phi < 0) ? -cos_phi : 0;

	int32_t lat_frac_q15 = (((eq_dist << 1) * 10486) + ((32768 - lat_insol_q15) * 22282)) >> 15;
	int32_t lat_cool = ((lat_frac_q15 * 142) + 16384) >> 15;
	if (eq_dist > 10800) {
		int64_t d = (int64_t)(eq_dist - 10800);
		const int64_t span = (int64_t)(16384 - 10800);
		const int64_t span2 = span * span;
		lat_cool += (int32_t)((d * d * 52LL + (span2 >> 1)) / span2);
	}
	int32_t inner_eclipse_cool = (inner_q15 * 4) >> 15;

	int32_t tm_var = (int32_t)(tm >> 16) - 128;
	int32_t tm_amp = (eq_dist > 11500) ? 12 : 18;
	int32_t sea_temp = 96 - lat_cool - inner_eclipse_cool + (tm_var * tm_amp / 128);
	if (sea_temp < -32000) sea_temp = -32000;
	if (sea_temp > 32000) sea_temp = 32000;
	return (int16_t)sea_temp;
}

static inline int16_t
nd_field_lat_climate_temp(int16_t pos_y, uint32_t tm, int32_t elev_rel)
{
	int32_t bio_temp = (int32_t)nd_field_lat_sea_temp(pos_y, tm) - nd_field_lapse_cool(elev_rel);
	if (bio_temp < -32000) bio_temp = -32000;
	if (bio_temp > 32000) bio_temp = 32000;
	return (int16_t)bio_temp;
}

/* Continuous physical equilibrium snowline altitude in world units:
 * T(z) = sea_temp - 81 * (z / snowRef) crosses ND_FIELD_TEMP_MIN (-36),
 * shifted lower by humid maritime snowpack and higher by arid rain-shadow interiors. */
static inline float
nd_field_snowline_z_wu(int16_t sea_temp, uint32_t rain)
{
	float snow_ref = nd_field_get_planet_scale().snowline_base_wu;
	if (snow_ref < 1550.0f) snow_ref = 1550.0f;
	float m = (float)rain / (float)ND_FIELD_RAIN_MAX;
	if (m < 0.0f) m = 0.0f;
	if (m > 1.0f) m = 1.0f;
	float thermal_z = ((float)((int32_t)sea_temp - (int32_t)ND_FIELD_TEMP_MIN) * (1.0f / 81.0f)) * snow_ref;
	float moist_shift = (0.50f - m) * 0.50f * snow_ref;
	float z = thermal_z + moist_shift;
	return (z > 0.0f) ? z : 0.0f;
}

static inline int16_t
nd_field_lat_climate_temp_q16(int32_t ry_q16, uint32_t tm, int32_t elev_rel)
{
	int16_t ry = (int16_t)(ry_q16 >> 16);
	uint32_t fy = (uint32_t)(ry_q16 & 0xFFFF);
	int16_t t0 = nd_field_lat_climate_temp(ry, tm, elev_rel);
	if (fy == 0)
		return t0;
	int16_t t1 = nd_field_lat_climate_temp((int16_t)(ry + 1), tm, elev_rel);
	uint32_t ty = noise_wfade5(fy, 16);
	return (int16_t)(t0 + (int32_t)(((int64_t)(t1 - t0) * ty) >> 16));
}

static inline int16_t
nd_field_diurnal_temp_delta(int16_t pos_x, int16_t pos_y, uint16_t sun_azimuth,
                            uint32_t rain, uint8_t is_water)
{
	int32_t signed_dot_q15 = nd_field_torus_signed_solar_q15(pos_x, pos_y, sun_azimuth);
	int32_t diurnal_amp = 15;
	if (is_water) {
		diurnal_amp = 13;
	} else if (rain < 200u) {
		diurnal_amp += (int32_t)(((200u - rain) * 3u) / 200u);
	}
	return (int16_t)((signed_dot_q15 * diurnal_amp) >> 15);
}

static inline int16_t
nd_field_torus_solar_cooling(int16_t pos_x, int16_t pos_y, uint16_t sun_azimuth)
{
	int32_t inc_q15 = nd_field_torus_solar_incidence_q15(pos_x, pos_y, sun_azimuth);
	return (int16_t)(((32768 - inc_q15) * ND_FIELD_SOLAR_TEMP_SPAN) >> 15);
}

static inline int16_t
nd_field_torus_latitude_cooling(int16_t pos_y)
{
	const uint32_t tm_neutral = 128u << 16;
	return (int16_t)(96 - nd_field_lat_climate_temp(pos_y, tm_neutral, 0));
}

static inline int16_t
nd_field_temp_at_azimuth(uint16_t obits, uint32_t he, uint32_t tm,
                         int16_t pos_x, int16_t pos_y, uint16_t sun_azimuth)
{
	(void)obits; (void)he;
	int16_t base_climate = nd_field_lat_climate_temp(pos_y, tm, 0);
	int16_t diurnal = nd_field_diurnal_temp_delta(pos_x, pos_y, sun_azimuth, 256u, 0);
	return (int16_t)(base_climate + diurnal);
}

static inline int16_t
nd_field_temp(uint16_t obits, uint32_t he, uint32_t tm, int16_t pos_x, int16_t pos_y)
{
	return nd_field_temp_at_azimuth(obits, he, tm, pos_x, pos_y, nd_field_get_sun_azimuth());
}

static inline uint32_t
nd_field_rain(uint32_t cl)
{
	return cl / ND_FIELD_RAIN_DIV;
}

/* ============================================================================
 * Whittaker 4x4 Biome Matrix & Topographic Refinement
 * ============================================================================ */
static inline uint8_t
nd_field_whittaker_cell(uint32_t rn_bit, int32_t tmp_bit, uint32_t rn)
{
	static const uint8_t s_grid[4][4] = {
		{ BIOME_COLD_DESERT, BIOME_TUNDRA, BIOME_TUNDRA, BIOME_BOREAL_FOREST },
		{ BIOME_COLD_DESERT, BIOME_SHRUBLAND, BIOME_CONIFEROUS_FOREST, BIOME_BOREAL_FOREST },
		{ BIOME_TEMPERATE_GRASSLAND, BIOME_MEDITERRANEAN, BIOME_WOODLAND, BIOME_TEMPERATE_RAINFOREST },
		{ BIOME_DESERT, BIOME_SAVANNAH, BIOME_TROPICAL_SEASONAL_FOREST, BIOME_TROPICAL_RAINFOREST }
	};
	if (tmp_bit < 0) tmp_bit = 0;
	if (tmp_bit > 3) tmp_bit = 3;
	if (rn_bit > 3) rn_bit = 3;
	uint8_t b = s_grid[tmp_bit][rn_bit];
	if (b == BIOME_WOODLAND && rn >= 312u)
		b = BIOME_TEMPERATE_SEASONAL_FOREST;
	return b;
}

static inline uint8_t
nd_field_bio_idx(uint32_t rn, int16_t tmp)
{
	if (tmp < ND_FIELD_TEMP_MIN)
		return BIOME_PERMANENT_ICE;
	else if (tmp >= ND_FIELD_TEMP_MAX)
		return BIOME_VOLCANIC;
	uint32_t rn_step = ND_FIELD_RAIN_MAX / 4;
	int32_t tmp_step = (ND_FIELD_TEMP_MAX - ND_FIELD_TEMP_MIN) / 4;
	uint32_t rn_bit = rn / (rn_step ? rn_step : 1u);
	if (rn_bit > 3) rn_bit = 3;
	int32_t tmp_bit = (tmp - ND_FIELD_TEMP_MIN) / (tmp_step ? tmp_step : 1);
	if (tmp_bit < 0) tmp_bit = 0;
	if (tmp_bit > 3) tmp_bit = 3;
	return nd_field_whittaker_cell(rn_bit, tmp_bit, rn);
}

static inline void
nd_field_bio_blend(uint32_t rn, int16_t tmp, uint8_t *bio_out, uint8_t *bio2_out, uint8_t *blend_out)
{
	uint32_t rn_step = ND_FIELD_RAIN_MAX / 4;
	int32_t tmp_step = (ND_FIELD_TEMP_MAX - ND_FIELD_TEMP_MIN) / 4;
	if (rn_step == 0) rn_step = 1;
	if (tmp_step == 0) tmp_step = 1;

	if (tmp <= ND_FIELD_TEMP_MIN) {
		uint8_t polar_adj = (rn < rn_step) ? BIOME_COLD_DESERT : BIOME_TUNDRA;
		int32_t d_ice = ND_FIELD_TEMP_MIN - tmp;
		if (d_ice < 16) {
			if (bio_out) *bio_out = BIOME_PERMANENT_ICE;
			if (bio2_out) *bio2_out = polar_adj;
			uint32_t t = (uint32_t)(16 - d_ice);
			if (blend_out) *blend_out = (uint8_t)((t * t * 128u) / 256u);
		} else {
			if (bio_out) *bio_out = BIOME_PERMANENT_ICE;
			if (bio2_out) *bio2_out = BIOME_PERMANENT_ICE;
			if (blend_out) *blend_out = 0;
		}
		return;
	}

	uint32_t rn_bit = rn / rn_step;
	if (rn_bit > 3) rn_bit = 3;
	int32_t tmp_bit = (tmp - ND_FIELD_TEMP_MIN) / tmp_step;
	if (tmp_bit > 3) tmp_bit = 3;
	if (tmp_bit < 0) tmp_bit = 0;

	uint8_t primary = nd_field_whittaker_cell(rn_bit, tmp_bit, rn);

	uint32_t rn_rem = rn - (rn_bit * rn_step);
	uint32_t rn_frac = (rn_rem * 256u) / rn_step;
	int32_t tmp_rem = (tmp - ND_FIELD_TEMP_MIN) - (tmp_bit * tmp_step);
	uint32_t tmp_frac = (uint32_t)((tmp_rem * 256) / tmp_step);

	int32_t d_rn = (rn_frac < 128u) ? (int32_t)rn_frac : (int32_t)(256u - rn_frac);
	int32_t d_tmp = (tmp_frac < 128u) ? (int32_t)tmp_frac : (int32_t)(256u - tmp_frac);

	uint8_t sec_rn = primary;
	if (rn_frac < 128u && rn_bit > 0) {
		uint32_t adj_rn = (rn_bit - 1) * rn_step + (rn_step >> 1);
		sec_rn = nd_field_whittaker_cell(rn_bit - 1, tmp_bit, adj_rn);
	} else if (rn_frac >= 128u && rn_bit < 3) {
		uint32_t adj_rn = (rn_bit + 1) * rn_step + (rn_step >> 1);
		sec_rn = nd_field_whittaker_cell(rn_bit + 1, tmp_bit, adj_rn);
	}

	uint8_t sec_tmp = primary;
	if (tmp_frac < 128u && tmp_bit > 0)
		sec_tmp = nd_field_whittaker_cell(rn_bit, tmp_bit - 1, rn);
	else if (tmp_frac >= 128u && tmp_bit < 3)
		sec_tmp = nd_field_whittaker_cell(rn_bit, tmp_bit + 1, rn);

	uint8_t secondary = primary;
	int32_t min_d = 128;

	if (tmp_bit == 0 && tmp_frac < 56u) {
		secondary = BIOME_PERMANENT_ICE;
		min_d = (int32_t)tmp_frac;
	} else if (tmp_bit == 2 && rn_bit == 2 && abs((int32_t)rn - 312) < 28) {
		secondary = (primary == BIOME_WOODLAND) ? BIOME_TEMPERATE_SEASONAL_FOREST : BIOME_WOODLAND;
		min_d = (abs((int32_t)rn - 312) * 56) / 28;
	} else if (d_rn < 56 && d_tmp < 56 && sec_rn != primary && sec_tmp != primary) {
		secondary = (d_rn <= d_tmp) ? sec_rn : sec_tmp;
		int32_t d_min = (d_rn < d_tmp) ? d_rn : d_tmp;
		int32_t d_max = (d_rn > d_tmp) ? d_rn : d_tmp;
		int32_t corner_pull = ((56 - d_max) * d_min) / 112;
		min_d = d_min - corner_pull;
		if (min_d < 0) min_d = 0;
	} else if (d_rn < d_tmp && sec_rn != primary) {
		min_d = d_rn;
		secondary = sec_rn;
	} else if (sec_tmp != primary) {
		min_d = d_tmp;
		secondary = sec_tmp;
	} else if (sec_rn != primary) {
		min_d = d_rn;
		secondary = sec_rn;
	}

	uint8_t blend = 0;
	if (min_d < 56 && secondary != primary) {
		uint32_t t = (uint32_t)(56 - min_d);
		blend = (uint8_t)((t * t * 128u) / (56u * 56u));
	}

	if (bio_out) *bio_out = primary;
	if (bio2_out) *bio2_out = secondary;
	if (blend_out) *blend_out = blend;
}

static inline void
nd_field_bio_blend_topo(uint32_t rn, int16_t tmp, int32_t elev_rel,
                        uint8_t *bio_out, uint8_t *bio2_out, uint8_t *blend_out)
{
	uint8_t b1 = 0, b2 = 0, bl = 0;
	nd_field_bio_blend(rn, tmp, &b1, &b2, &bl);

	int32_t alp_min_wu = (int32_t)(nd_field_get_planet_scale().snowline_base_wu * 0.38f);
	if (elev_rel >= alp_min_wu && tmp >= -22 && tmp <= 28 && rn >= 115u && b1 != BIOME_PERMANENT_ICE) {
		int32_t d_elev = (elev_rel - alp_min_wu) / 45;
		int32_t d_cold = (tmp - (-22)) * 2;
		int32_t d_warm = (28 - tmp) * 2;
		int32_t edge = d_elev;
		if (d_cold < edge) edge = d_cold;
		if (d_warm < edge) edge = d_warm;
		b2 = b1;
		b1 = BIOME_ALPINE_MEADOW;
		if (edge < 40) {
			uint32_t t_q16 = (uint32_t)(((40 - edge) * 65536) / 40);
			uint32_t u_q16 = noise_wfade5(t_q16, 16);
			bl = (uint8_t)((u_q16 * 240u) >> 16);
		} else {
			bl = 0;
		}
	} else if (elev_rel >= 0 && elev_rel <= 15 && tmp >= -6 && tmp <= 88 &&
	           rn >= 305u && b1 != BIOME_PERMANENT_ICE) {
		int32_t d_top = 15 - elev_rel;
		int32_t edge_w_q16 = (d_top >= 8) ? 65536 : ((d_top * 65536) / 8);
		b2 = b1;
		b1 = BIOME_WETLAND;
		if (edge_w_q16 < 65536) {
			uint32_t t_q16 = (uint32_t)(65536 - edge_w_q16);
			uint32_t u_q16 = noise_wfade5(t_q16, 16);
			bl = (uint8_t)((u_q16 * 252u) >> 16);
			if (bl < 2u) bl = 2u;
		} else {
			bl = 0;
		}
	}

	if (bio_out) *bio_out = b1;
	if (bio2_out) *bio2_out = b2;
	if (blend_out) *blend_out = bl;
}

/* ============================================================================
 * ONE Continuous Multi-Scale Surface Engine (built on libchaff chaff_surf_t)
 *
 * Zero room-grid lattice, zero seam-fade patches, zero bolt-on orogeny.
 * Every octave from planetary continents (2^(21+Δ) wu) down to lamb-scale
 * contours (2^5 = 32 wu = 0.71 m) is one continuous torus-periodic cascade.
 * ============================================================================ */

#define ND_FIELD_ELEV_SEED_BASE 0x48455C5Au

typedef struct {
	uint16_t     world;
	uint8_t      planet_bits;
	uint8_t      valid;
	uint32_t     epoch;
	float        sea_bias_wu;
	float        max_elev_wu;
	float        min_elev_wu;
	float        warp_lip;       /* Analytical upper bound on (1 + ||J_warp||) */
	chaff_surf_t elev;           /* THE ONE continuous elevation heightfield */
	chaff_surf_t temp_var;       /* Continuous band-limited temperature anomaly */
	chaff_surf_t rain_var;       /* Continuous band-limited moisture anomaly */
} nd_field_surfaces_t;

static inline void
nd_field_build_surfaces(uint16_t world, uint8_t pbits, nd_field_surfaces_t *out)
{
	memset(out, 0, sizeof(*out));
	if (pbits < ND_FIELD_PLANET_BITS_MIN) pbits = ND_FIELD_PLANET_BITS_MIN;
	if (pbits > ND_FIELD_PLANET_BITS_MAX) pbits = ND_FIELD_PLANET_BITS_MAX;

	uint8_t bit_delta = (uint8_t)(pbits - ND_FIELD_PLANET_BITS_MIN);
	nd_planet_scale_t ps = nd_planet_scale_for_bits(pbits,
	                                                nd_field_get_room_w(),
	                                                nd_field_get_room_h());
	uint32_t seed = ND_FIELD_ELEV_SEED_BASE ^ ((uint32_t)world * 0x9E3779B1u);
	float relief_ratio = (float)ps.max_elev_wu / 144000.0f;
	float base_amp = 100000.0f * relief_ratio;

	out->world       = world;
	out->planet_bits = pbits;
	out->epoch       = nd_field_get_planet_epoch();
	out->max_elev_wu = (float)ps.max_elev_wu;
	out->min_elev_wu = (float)ps.min_elev_wu;

	/* 1. Continuous planetary elevation heightfield:
	 *    Exact integer torus (5 << (21+Δ)) x (4 << (21+Δ)), 1:1 physical isotropy,
	 *    3-octave diffeomorphic macro tectonic warp (zero valley stretching),
	 *    Hurst-eroded persistence (0.465 -> bold cordilleras, silky walkable meadows),
	 *    smooth C2 ridged multifractal + slope-damped erosion across all octaves. */
	out->elev.seed              = seed;
	out->elev.warp_seed         = seed ^ 0x51A7F3C9u;
	out->elev.max_shift         = (uint8_t)(21u + bit_delta);
	out->elev.min_shift         = 5u; /* 32 wu = 0.71 m smooth ground floor */
	out->elev.warp_max_shift    = (uint8_t)(21u + bit_delta);
	out->elev.warp_min_shift    = (uint8_t)(19u + bit_delta);
	out->elev.period_base_shift = (uint8_t)(21u + bit_delta);
	out->elev.period_nx         = 5u;
	out->elev.period_ny         = 4u;
	out->elev.base_amp          = base_amp;
	out->elev.persistence       = 0.465f;
	out->elev.warp_amp          = 220000.0f * (float)(1u << bit_delta);
	out->elev.ridge_mix         = 0.28f;
	out->elev.ridge_eps         = 0.08f;
	out->elev.slope_damp        = 2.5f;
	out->elev.flags             = 0u;

	/* Sea-level bias calibrated for ~64% ocean / ~36% continents on Earth-like worlds. */
	out->sea_bias_wu = 0.339f * base_amp;

	/* Analytical Lipschitz upper bound on domain-warp Jacobian (for O(1) patch bounds). */
	{
		int n_wo = (int)out->elev.warp_max_shift - (int)out->elev.warp_min_shift + 1;
		float wnorm = 0.0f, wa = 1.0f;
		for (int i = 0; i < n_wo; i++) { wnorm += wa; wa *= 0.5f; }
		float wamp = out->elev.warp_amp / (wnorm > 0.0f ? wnorm : 1.0f);
		float lip = 0.0f;
		for (int s = (int)out->elev.warp_max_shift; s >= (int)out->elev.warp_min_shift; s--) {
			lip += (wamp / (float)(1u << (unsigned)s)) * 2.2f;
			wamp *= 0.5f;
		}
		out->warp_lip = 1.0f + lip;
	}

	/* 2. Continuous torus-periodic temperature anomaly (zero orbital biome mosaicing). */
	out->temp_var.seed              = seed ^ 0xA341316Cu;
	out->temp_var.warp_seed         = seed ^ 0xC8013EA4u;
	out->temp_var.max_shift         = (uint8_t)(20u + bit_delta);
	out->temp_var.min_shift         = (uint8_t)(13u + bit_delta);
	out->temp_var.warp_max_shift    = (uint8_t)(21u + bit_delta);
	out->temp_var.warp_min_shift    = (uint8_t)(19u + bit_delta);
	out->temp_var.period_base_shift = (uint8_t)(21u + bit_delta);
	out->temp_var.period_nx         = 5u;
	out->temp_var.period_ny         = 4u;
	out->temp_var.base_amp          = 0.55f;
	out->temp_var.persistence       = 0.55f;
	out->temp_var.warp_amp          = 220000.0f * (float)(1u << bit_delta);
	out->temp_var.ridge_mix         = 0.0f;
	out->temp_var.ridge_eps         = 0.06f;
	out->temp_var.slope_damp        = 0.0f;
	out->temp_var.flags             = 0u;

	/* 3. Continuous torus-periodic moisture anomaly (zero orbital biome mosaicing). */
	out->rain_var.seed              = seed ^ 0xAD90777Du;
	out->rain_var.warp_seed         = seed ^ 0x7E95761Eu;
	out->rain_var.max_shift         = (uint8_t)(20u + bit_delta);
	out->rain_var.min_shift         = (uint8_t)(13u + bit_delta);
	out->rain_var.warp_max_shift    = (uint8_t)(21u + bit_delta);
	out->rain_var.warp_min_shift    = (uint8_t)(19u + bit_delta);
	out->rain_var.period_base_shift = (uint8_t)(21u + bit_delta);
	out->rain_var.period_nx         = 5u;
	out->rain_var.period_ny         = 4u;
	out->rain_var.base_amp          = 0.58f;
	out->rain_var.persistence       = 0.55f;
	out->rain_var.warp_amp          = 240000.0f * (float)(1u << bit_delta);
	out->rain_var.ridge_mix         = 0.0f;
	out->rain_var.ridge_eps         = 0.06f;
	out->rain_var.slope_damp        = 0.0f;
	out->rain_var.flags             = 0u;

	out->valid = 1u;
}

static inline const nd_field_surfaces_t *
nd_field_get_surfaces(uint16_t world)
{
	static _CHAFF_TLS nd_field_surfaces_t s_cache[8];
	uint8_t pbits = nd_field_get_planet_bits();
	uint32_t epoch = nd_field_get_planet_epoch();
	nd_field_surfaces_t *slot = &s_cache[world & 7u];
	if (!slot->valid || slot->world != world || slot->planet_bits != pbits || slot->epoch != epoch) {
		nd_field_build_surfaces(world, pbits, slot);
	}
	return slot;
}

/* Public descriptor getters for GPU UBO packing (Seven) and tools */
static inline void
nd_field_get_elev_surf(uint16_t world, chaff_surf_t *out_surf)
{
	if (!out_surf) return;
	*out_surf = nd_field_get_surfaces(world)->elev;
}

static inline void
nd_field_get_elev_params(uint16_t world, float *out_sea_bias_wu,
                         float *out_max_elev_wu, float *out_min_elev_wu)
{
	const nd_field_surfaces_t *s = nd_field_get_surfaces(world);
	if (out_sea_bias_wu) *out_sea_bias_wu = s->sea_bias_wu;
	if (out_max_elev_wu) *out_max_elev_wu = s->max_elev_wu;
	if (out_min_elev_wu) *out_min_elev_wu = s->min_elev_wu;
}

/* Smooth C1 strictly monotonic hypsometric transfer function + exact analytical derivative:
 *   - Exact C1 match across sea level (u = 0): gentle beaches & shallow shelves, zero cliff kink.
 *   - Land (u >= 0, normalized by 0.240 * base_amp): coastal plains (~52%) -> rolling hills (~28%)
 *     -> dramatic alpine cordilleras (~20%) asymptotically soft-capped below max_elev_wu.
 *   - Ocean (u < 0, normalized by 0.720 * base_amp): littoral beach -> continental shelf ->
 *     abyssal plain & trenches asymptotically soft-capped above min_elev_wu.
 *   - Matches GLSL `nd_gpu_hypsometry_deriv_from_z` in <nd/field_glsl.h> identically. */
static inline float
nd_field_hypsometry_f(float raw_wu, float sea_bias_wu, float base_amp,
                      float max_elev_wu, float min_elev_wu,
                      float *out_dh_draw)
{
	float inv_scale = 1.0f / (base_amp > 1.0f ? base_amp : 1.0f);
	float u = (raw_wu - sea_bias_wu) * inv_scale;
	float max_e = (max_elev_wu > 1000.0f) ? max_elev_wu : 144000.0f;

	if (u >= 0.0f) {
		const float inv_land = 1.0f / 0.240f;
		float ul = u * inv_land;
		float ul2 = ul * ul;
		float z = max_e * (0.024f * ul + 0.060f * ul2 + 1.250f * ul2 * ul);
		float dz_dul = max_e * (0.024f + 0.120f * ul + 3.750f * ul2);
		float knee = 0.72f * max_e;
		float dh_dz = 1.0f;
		if (z > knee) {
			float head = max_e - knee;
			float over = z - knee;
			float denom = head + over;
			z = knee + (head * over) / denom;
			float ratio = head / denom;
			dh_dz = ratio * ratio;
		}
		if (out_dh_draw) *out_dh_draw = dh_dz * dz_dul * inv_land * inv_scale;
		return z;
	} else {
		const float inv_ocean = 1.0f / 0.720f;
		float min_mag = (-min_elev_wu > 1000.0f) ? (-min_elev_wu) : 144000.0f;
		/* Exact C1 slope match at u == 0: dz/du = max_e * (0.024 / 0.240) */
		float c0 = (0.024f * 0.720f / 0.240f) * (max_e / min_mag);
		float vo = (-u) * inv_ocean;
		float vo2 = vo * vo;
		float d = min_mag * (c0 * vo + 1.15f * vo2 + 1.45f * vo2 * vo);
		float dd_dvo = min_mag * (c0 + 2.30f * vo + 4.35f * vo2);
		float knee = 0.72f * min_mag;
		float dh_dd = 1.0f;
		if (d > knee) {
			float head = min_mag - knee;
			float over = d - knee;
			float denom = head + over;
			d = knee + (head * over) / denom;
			float ratio = head / denom;
			dh_dd = ratio * ratio;
		}
		if (out_dh_draw) *out_dh_draw = dh_dd * dd_dvo * inv_ocean * inv_scale;
		return -d;
	}
}

/* ============================================================================
 * Sample Struct & Conversion Helpers
 * ============================================================================ */
typedef struct {
	int32_t  elevation;        /* Total elevation H (wu) */
	int32_t  elevation_q12_4;  /* Sub-pixel elevation in Q27.4 fixed-point (16 sub-units/wu) */
	int32_t  coarse_elev;      /* Coarse baseline elevation (wu) */
	int32_t  fine_elev;        /* Local detail delta H - coarse (wu) */
	int32_t  water_level;      /* W (wu) */
	int32_t  depth;            /* max(0, W - H) (wu) */
	uint8_t  is_water;         /* H < W */
	int16_t  temp;             /* Live temperature (climate_temp + diurnal day/night delta) */
	int16_t  climate_temp;     /* Mean annual latitudinal & alpine climate temperature */
	uint32_t rain;             /* Rain (0..ND_FIELD_RAIN_MAX) */
	uint8_t  bio;              /* Primary biome */
	uint8_t  bio2;             /* Secondary biome */
	uint8_t  blend;            /* Biome blend factor (0..128) */
	uint8_t  river_carve_q4;   /* Legacy upland river incision (0) */
	float    grad_x;           /* Exact analytical dH/dx (wu/wu) */
	float    grad_y;           /* Exact analytical dH/dy (wu/wu) */
} nd_field_sample_t;

static inline int16_t
nd_field_elevation_to_block(int32_t elev_q12_4)
{
	int32_t blk = elev_q12_4 >> 4;
	if (blk > 32767) blk = 32767;
	if (blk < -32768) blk = -32768;
	return (int16_t)blk;
}

static inline int32_t
nd_field_elevation_to_wu(int32_t elev_q12_4)
{
	return elev_q12_4 >> 4;
}

static inline int32_t
nd_field_lod_to_step_q16(uint8_t lod)
{
	if (lod == 0) return 256 << 16;
	if (lod == 1) return 8 << 16;
	if (lod == 2) return 4 << 16;
	if (lod == 3) return 0;
	uint8_t sh = (uint8_t)(lod - 3);
	if (sh > 10) sh = 10;
	return (int32_t)(1u << (sh + 15u));
}

static inline int32_t
nd_field_float_to_q4(float h_wu)
{
	float q = h_wu * 16.0f;
	if (q > 8000000.0f) q = 8000000.0f;
	if (q < -8000000.0f) q = -8000000.0f;
	return chaff_fast_floor_i32(q + 0.5f);
}

static inline int32_t
nd_field_float_to_i32(float h_wu)
{
	if (h_wu > 500000.0f) h_wu = 500000.0f;
	if (h_wu < -500000.0f) h_wu = -500000.0f;
	return chaff_fast_floor_i32(h_wu + 0.5f);
}

/* Core single-point elevation evaluator from ONE continuous surface:
 *   - For step_wu >= ND_FIELD_COARSE_STEP_WU (256 wu): ONE chaff_surf_eval_i32 call.
 *   - For step_wu <  ND_FIELD_COARSE_STEP_WU (ground/close): exact additive partition
 *     coarse = eval(256 wu) + band(step_wu, 256 wu), guaranteeing bit-exact coarse invariance. */
static inline void
nd_field_eval_elev_core(const nd_field_surfaces_t *s, float step_wu,
                        int32_t wx, int32_t wy,
                        int32_t *out_total_q4, int32_t *out_coarse_q4, int32_t *out_fine_q4,
                        float *out_gx, float *out_gy)
{
	float dh_draw = 0.0f;
	if (step_wu >= ND_FIELD_COARSE_STEP_WU) {
		chaff_eval_t ev = chaff_surf_eval_i32(&s->elev, wx, wy, step_wu);
		float h_wu = nd_field_hypsometry_f(ev.val, s->sea_bias_wu, s->elev.base_amp,
		                                   s->max_elev_wu, s->min_elev_wu, &dh_draw);
		int32_t c_q4 = nd_field_float_to_i32(h_wu) << 4;
		if (out_total_q4)  *out_total_q4  = c_q4;
		if (out_coarse_q4) *out_coarse_q4 = c_q4;
		if (out_fine_q4)   *out_fine_q4   = 0;
		if (out_gx)        *out_gx        = ev.dx * dh_draw;
		if (out_gy)        *out_gy        = ev.dy * dh_draw;
		return;
	}

	chaff_eval_t coarse = chaff_surf_eval_i32(&s->elev, wx, wy, ND_FIELD_COARSE_STEP_WU);
	chaff_eval_t band   = chaff_surf_eval_band_split(&s->elev, wx, 0.0f, wy, 0.0f,
	                                                 step_wu, ND_FIELD_COARSE_STEP_WU,
	                                                 coarse.dx, coarse.dy);
	float h_coarse_wu = nd_field_hypsometry_f(coarse.val, s->sea_bias_wu, s->elev.base_amp,
	                                          s->max_elev_wu, s->min_elev_wu, NULL);
	float h_total_wu  = nd_field_hypsometry_f(coarse.val + band.val, s->sea_bias_wu, s->elev.base_amp,
	                                          s->max_elev_wu, s->min_elev_wu, &dh_draw);

	int32_t c_q4 = nd_field_float_to_i32(h_coarse_wu) << 4;
	int32_t t_q4 = nd_field_float_to_q4(h_total_wu);
	int32_t f_q4 = t_q4 - c_q4;
	int32_t max_f = (int32_t)ND_FIELD_FINE_AMP_BUDGET << 4;
	if (f_q4 > max_f)  { f_q4 = max_f;  t_q4 = c_q4 + f_q4; }
	if (f_q4 < -max_f) { f_q4 = -max_f; t_q4 = c_q4 + f_q4; }

	if (out_total_q4)  *out_total_q4  = t_q4;
	if (out_coarse_q4) *out_coarse_q4 = c_q4;
	if (out_fine_q4)   *out_fine_q4   = f_q4;
	if (out_gx)        *out_gx        = (coarse.dx + band.dx) * dh_draw;
	if (out_gy)        *out_gy        = (coarse.dy + band.dy) * dh_draw;
}

/* Finalize climate, biome, water, and sample fields from evaluated elevation + climate values */
static inline nd_field_sample_t
nd_field_finalize_sample(uint16_t world, uint8_t lod, int32_t wx, int32_t wy,
                         int32_t total_q4, int32_t coarse_q4, int32_t fine_q4,
                         float grad_x, float grad_y,
                         float tv_val, float rv_val,
                         uint16_t sun_azimuth)
{
	nd_field_sample_t s;
	memset(&s, 0, sizeof(s));

	int32_t rx_q16 = 0, ry_q16 = 0;
	nd_field_world_to_room_q16(wx, wy, &rx_q16, &ry_q16);
	uint8_t bit_delta = (uint8_t)(nd_field_get_planet_bits() - ND_FIELD_PLANET_BITS_MIN);
	int32_t lat_ry_q16 = (bit_delta > 0u) ? (ry_q16 >> bit_delta) : ry_q16;
	int32_t lon_rx_q16 = (bit_delta > 0u) ? (rx_q16 >> bit_delta) : rx_q16;
	int16_t room_x = (int16_t)(lon_rx_q16 >> 16);
	int16_t room_y = (int16_t)(lat_ry_q16 >> 16);

	/* Continuous poloidal distance from equatorial plane (0 at equators, 16384 at polar crowns) */
	uint32_t fy_lat = (uint32_t)(lat_ry_q16 & 0xFFFF);
	int32_t abs_ry0 = abs((int32_t)room_y);
	int32_t eq_dist = (abs_ry0 <= 16384) ? abs_ry0 : (32768 - abs_ry0);
	if (fy_lat != 0u) {
		int16_t ry1 = (int16_t)(room_y + 1);
		int32_t abs_ry1 = abs((int32_t)ry1);
		int32_t eq_dist1 = (abs_ry1 <= 16384) ? abs_ry1 : (32768 - abs_ry1);
		eq_dist += (int32_t)(((int64_t)(eq_dist1 - eq_dist) * fy_lat) >> 16);
	}

	/* Map continuous temp_var & rain_var (roughly [-1, +1]) to climate ranges */
	float t_clamped = tv_val;
	if (t_clamped < -1.0f) t_clamped = -1.0f;
	if (t_clamped >  1.0f) t_clamped =  1.0f;
	uint32_t tm_raw = (uint32_t)((int32_t)(128.0f + t_clamped * 120.0f) << 16);

	float r_clamped = rv_val;
	if (r_clamped < -1.0f) r_clamped = -1.0f;
	if (r_clamped >  1.0f) r_clamped =  1.0f;
	int32_t rn_val = 256 + (int32_t)(r_clamped * 240.0f);

	/* Planetary Hadley-cell & mid-latitude storm track moisture belts */
	if (eq_dist < 2800) {
		rn_val += ((2800 - eq_dist) * 85) / 2800;
	}
	if (eq_dist >= 3000 && eq_dist <= 6200) {
		int32_t hadley_center = abs(eq_dist - 4600);
		if (hadley_center < 1600) {
			int32_t t_hadley = 1600 - hadley_center;
			int32_t desert_rn = 72 + ((rn_val * 42) / 512);
			rn_val = rn_val - (((rn_val - desert_rn) * t_hadley * 78) / (1600 * 100));
		}
	}
	if (eq_dist >= 6200 && eq_dist <= 9800) {
		int32_t mid_dist = abs(eq_dist - 7800);
		if (mid_dist < 1600 && rn_val < 420) {
			rn_val += ((420 - rn_val) * (1600 - mid_dist) * 58) / (1600 * 100);
		}
	}
	if (eq_dist >= 9800 && eq_dist <= 12800) {
		int32_t bor_dist = abs(eq_dist - 11300);
		if (bor_dist < 1500) {
			rn_val += ((1500 - bor_dist) * 85) / 1500;
		}
	}

	/* Analytical orographic precipitation lift / leeward rain shadow using exact grad_x */
	s.water_level = nd_field_water_level(world);
	int32_t elev_rel_coarse = (coarse_q4 >> 4) - s.water_level;
	if (elev_rel_coarse > 900) {
		float wind_x = -cosf(3.14159265f * ((float)eq_dist / 10922.0f));
		float upslope = wind_x * grad_x;
		float alt_fac = (float)(elev_rel_coarse - 900) / 18000.0f;
		if (alt_fac > 1.0f) alt_fac = 1.0f;
		float oro = upslope * 140.0f * alt_fac;
		if (oro > 48.0f) oro = 48.0f;
		if (oro < -64.0f) oro = -64.0f;
		rn_val += (int32_t)oro;
	}

	if (rn_val < 0) rn_val = 0;
	if (rn_val > (int32_t)ND_FIELD_RAIN_MAX) rn_val = (int32_t)ND_FIELD_RAIN_MAX;
	s.rain = (uint32_t)rn_val;

	int16_t bio_temp = nd_field_lat_climate_temp_q16(lat_ry_q16, tm_raw, elev_rel_coarse);
	uint8_t coarse_water = (coarse_q4 < (s.water_level << 4)) ? 1u : 0u;
	int16_t diurnal_delta = nd_field_diurnal_temp_delta(room_x, room_y, sun_azimuth, s.rain, coarse_water);
	s.climate_temp = bio_temp;
	s.temp = (int16_t)(bio_temp + diurnal_delta);
	nd_field_bio_blend_topo(s.rain, bio_temp, elev_rel_coarse, &s.bio, &s.bio2, &s.blend);

	/* Riparian oasis wicking near water table in arid zones */
	if (elev_rel_coarse >= 0 && elev_rel_coarse < 12 && (s.bio == BIOME_DESERT || s.rain < 150u)) {
		int32_t oasis_wick = ((12 - elev_rel_coarse) * 115) / 12;
		s.rain += (uint32_t)oasis_wick;
		if (s.rain > ND_FIELD_RAIN_MAX) s.rain = ND_FIELD_RAIN_MAX;
		nd_field_bio_blend_topo(s.rain, bio_temp, elev_rel_coarse, &s.bio, &s.bio2, &s.blend);
	}

	s.coarse_elev     = coarse_q4 >> 4;
	s.fine_elev       = fine_q4 >> 4;
	s.elevation       = total_q4 >> 4;
	s.elevation_q12_4 = (lod == 0) ? (s.elevation << 4) : total_q4;
	s.grad_x          = grad_x;
	s.grad_y          = grad_y;
	s.river_carve_q4  = 0u;

	if (s.elevation < s.water_level) {
		s.is_water = 1u;
		s.depth = s.water_level - s.elevation;
	} else {
		s.is_water = 0u;
		s.depth = 0;
	}
	return s;
}

/* ============================================================================
 * Public Field Sampling API (Scalar, 4-Wide Batch, Row Scanline, Patch Bounds)
 * Float step_wu entry points avoid Q15.16 int32 overflow at orbital levels (L >= 14).
 * ============================================================================ */
static inline nd_field_sample_t
nd_field_sample_step_f_at_azimuth(uint16_t world, uint8_t lod, float step_wu,
                                  int32_t wx, int32_t wy, uint16_t sun_azimuth)
{
	const nd_field_surfaces_t *s = nd_field_get_surfaces(world);
	if (step_wu < 0.0f) step_wu = 0.0f;
	if (lod == 0 && step_wu < ND_FIELD_COARSE_STEP_WU)
		step_wu = ND_FIELD_COARSE_STEP_WU;

	int32_t total_q4 = 0, coarse_q4 = 0, fine_q4 = 0;
	float gx = 0.0f, gy = 0.0f;
	nd_field_eval_elev_core(s, step_wu, wx, wy, &total_q4, &coarse_q4, &fine_q4, &gx, &gy);

	chaff_eval_t tv = chaff_surf_eval_i32(&s->temp_var, wx, wy, step_wu);
	chaff_eval_t rv = chaff_surf_eval_i32(&s->rain_var, wx, wy, step_wu);

	return nd_field_finalize_sample(world, lod, wx, wy,
	                                total_q4, coarse_q4, fine_q4,
	                                gx, gy, tv.val, rv.val, sun_azimuth);
}

static inline nd_field_sample_t
nd_field_sample_step_f(uint16_t world, float step_wu, int32_t wx, int32_t wy)
{
	uint8_t lod = (step_wu >= ND_FIELD_COARSE_STEP_WU) ? 0u : 3u;
	return nd_field_sample_step_f_at_azimuth(world, lod, step_wu, wx, wy,
	                                         nd_field_get_sun_azimuth());
}

static inline nd_field_sample_t
nd_field_sample_step_at_azimuth(uint16_t world, uint8_t lod, int32_t step_q16,
                                int32_t wx, int32_t wy, uint16_t sun_azimuth)
{
	float step_wu = (step_q16 > 0) ? ((float)step_q16 * (1.0f / 65536.0f)) : 0.0f;
	return nd_field_sample_step_f_at_azimuth(world, lod, step_wu, wx, wy, sun_azimuth);
}

static inline nd_field_sample_t
nd_field_sample_step(uint16_t world, int32_t step_q16, int32_t wx, int32_t wy)
{
	uint8_t lod = (step_q16 >= (256 << 16)) ? 0u : 3u;
	return nd_field_sample_step_at_azimuth(world, lod, step_q16, wx, wy,
	                                       nd_field_get_sun_azimuth());
}

static inline nd_field_sample_t
nd_field_sample_at_azimuth(uint16_t world, uint8_t lod, int32_t wx, int32_t wy, uint16_t sun_azimuth)
{
	return nd_field_sample_step_at_azimuth(world, lod, nd_field_lod_to_step_q16(lod),
	                                       wx, wy, sun_azimuth);
}

static inline nd_field_sample_t
nd_field_sample(uint16_t world, uint8_t lod, int32_t wx, int32_t wy)
{
	return nd_field_sample_at_azimuth(world, lod, wx, wy, nd_field_get_sun_azimuth());
}

/* 4-wide batch sampler bit-exact with 4 calls to nd_field_sample_step_f(world, step_wu, wx[k], wy) */
static inline void
nd_field_sample_4x_f(uint16_t world, float step_wu,
                     const int32_t wx[4], int32_t wy, nd_field_sample_t out[4])
{
	const nd_field_surfaces_t *s = nd_field_get_surfaces(world);
	uint16_t sun_azimuth = nd_field_get_sun_azimuth();
	if (step_wu < 0.0f) step_wu = 0.0f;
	uint8_t lod = (step_wu >= ND_FIELD_COARSE_STEP_WU) ? 0u : 3u;
	if (lod == 0 && step_wu < ND_FIELD_COARSE_STEP_WU)
		step_wu = ND_FIELD_COARSE_STEP_WU;

	int32_t wy4[4] = { wy, wy, wy, wy };
	chaff_eval_t tv4[4], rv4[4];
	chaff_surf_eval_i32_4x(&s->temp_var, wx, wy4, step_wu, tv4);
	chaff_surf_eval_i32_4x(&s->rain_var, wx, wy4, step_wu, rv4);

	if (step_wu >= ND_FIELD_COARSE_STEP_WU) {
		chaff_eval_t ev4[4];
		chaff_surf_eval_i32_4x(&s->elev, wx, wy4, step_wu, ev4);
		for (int k = 0; k < 4; k++) {
			float dh_draw = 0.0f;
			float h_wu = nd_field_hypsometry_f(ev4[k].val, s->sea_bias_wu, s->elev.base_amp,
			                                   s->max_elev_wu, s->min_elev_wu, &dh_draw);
			int32_t c_q4 = nd_field_float_to_i32(h_wu) << 4;
			out[k] = nd_field_finalize_sample(world, lod, wx[k], wy,
			                                  c_q4, c_q4, 0,
			                                  ev4[k].dx * dh_draw, ev4[k].dy * dh_draw,
			                                  tv4[k].val, rv4[k].val, sun_azimuth);
		}
		return;
	}

	chaff_eval_t c4[4];
	chaff_surf_eval_i32_4x(&s->elev, wx, wy4, ND_FIELD_COARSE_STEP_WU, c4);
	int32_t max_f = (int32_t)ND_FIELD_FINE_AMP_BUDGET << 4;
	for (int k = 0; k < 4; k++) {
		chaff_eval_t band = chaff_surf_eval_band_split(&s->elev, wx[k], 0.0f, wy, 0.0f,
		                                               step_wu, ND_FIELD_COARSE_STEP_WU,
		                                               c4[k].dx, c4[k].dy);
		float h_coarse_wu = nd_field_hypsometry_f(c4[k].val, s->sea_bias_wu, s->elev.base_amp,
		                                          s->max_elev_wu, s->min_elev_wu, NULL);
		float dh_draw = 0.0f;
		float h_total_wu  = nd_field_hypsometry_f(c4[k].val + band.val, s->sea_bias_wu, s->elev.base_amp,
		                                          s->max_elev_wu, s->min_elev_wu, &dh_draw);
		int32_t c_q4 = nd_field_float_to_i32(h_coarse_wu) << 4;
		int32_t t_q4 = nd_field_float_to_q4(h_total_wu);
		int32_t f_q4 = t_q4 - c_q4;
		if (f_q4 > max_f)  { f_q4 = max_f;  t_q4 = c_q4 + f_q4; }
		if (f_q4 < -max_f) { f_q4 = -max_f; t_q4 = c_q4 + f_q4; }
		out[k] = nd_field_finalize_sample(world, lod, wx[k], wy,
		                                  t_q4, c_q4, f_q4,
		                                  (c4[k].dx + band.dx) * dh_draw,
		                                  (c4[k].dy + band.dy) * dh_draw,
		                                  tv4[k].val, rv4[k].val, sun_azimuth);
	}
}

static inline void
nd_field_sample_4x(uint16_t world, int32_t step_q16,
                   const int32_t wx[4], int32_t wy, nd_field_sample_t out[4])
{
	float step_wu = (step_q16 > 0) ? ((float)step_q16 * (1.0f / 65536.0f)) : 0.0f;
	nd_field_sample_4x_f(world, step_wu, wx, wy, out);
}

/* Scanline row sampler bit-exact with nd_field_sample_step_f over [ox, ox + span_w] */
static inline void
nd_field_sample_row_f(uint16_t world, float step_wu, int32_t wy,
                      int32_t ox, int32_t span_w, uint32_t count,
                      nd_field_sample_t *out_row)
{
	if (!out_row || count == 0u) return;
	int32_t gdim = (count > 1u) ? (int32_t)(count - 1u) : 1;
	uint32_t col = 0u;
	for (; col + 4u <= count; col += 4u) {
		int32_t wx4[4];
		for (int k = 0; k < 4; k++) {
			wx4[k] = ox + (int32_t)(((int64_t)(col + (uint32_t)k) * span_w) / gdim);
		}
		nd_field_sample_4x_f(world, step_wu, wx4, wy, &out_row[col]);
	}
	for (; col < count; col++) {
		int32_t wx = ox + (int32_t)(((int64_t)col * span_w) / gdim);
		out_row[col] = nd_field_sample_step_f(world, step_wu, wx, wy);
	}
}

static inline void
nd_field_sample_row_step(uint16_t world, int32_t step_q16, int32_t wy,
                         int32_t ox, int32_t span_w, uint32_t count,
                         nd_field_sample_t *out_row)
{
	float step_wu = (step_q16 > 0) ? ((float)step_q16 * (1.0f / 65536.0f)) : 0.0f;
	nd_field_sample_row_f(world, step_wu, wy, ox, span_w, count, out_row);
}

/* O(1) strictly conservative, patch-tight elevation bounding box [out_min_z, out_max_z].
 * Evaluates the 4 patch corners and bounds interior deviation from their bilinear convex hull
 * via per-octave 2nd-order curvature + C2 ridge concavity remainder (capped by octave span),
 * then maps through strictly monotonic nd_field_hypsometry_f. 12x tighter than 1st-order
 * Lipschitz while remaining provably conservative across all LOD levels 0..14. */
static inline void
nd_field_elevation_bounds(uint16_t world, int32_t ox, int32_t oy,
                          int32_t w, int32_t h,
                          float *out_min_z, float *out_max_z)
{
	const nd_field_surfaces_t *s = nd_field_get_surfaces(world);
	const chaff_surf_t *c = &s->elev;
	if (w < 0) { ox += w; w = -w; }
	if (h < 0) { oy += h; h = -h; }

	float c00 = chaff_surf_eval_i32(c, ox,     oy,     0.0f).val;
	float c10 = chaff_surf_eval_i32(c, ox + w, oy,     0.0f).val;
	float c01 = chaff_surf_eval_i32(c, ox,     oy + h, 0.0f).val;
	float c11 = chaff_surf_eval_i32(c, ox + w, oy + h, 0.0f).val;
	float r_min = c00, r_max = c00;
	if (c10 < r_min) r_min = c10;
	if (c10 > r_max) r_max = c10;
	if (c01 < r_min) r_min = c01;
	if (c01 > r_max) r_max = c01;
	if (c11 < r_min) r_min = c11;
	if (c11 > r_max) r_max = c11;

	float w_eff = (float)w * s->warp_lip;
	float h_eff = (float)h * s->warp_lip;
	float wh2_8 = 0.125f * (w_eff * w_eff + h_eff * h_eff);
	float d_eff = 0.5f * hypotf(w_eff, h_eff);

	float amp = c->base_amp;
	float pers = (c->persistence > 0.0f) ? c->persistence : 0.5f;
	float rmix = c->ridge_mix;
	if (rmix < 0.0f) rmix = 0.0f;
	if (rmix > 1.0f) rmix = 1.0f;
	float reps = (c->ridge_eps > 1e-4f) ? c->ridge_eps : 0.06f;
	float r_min_v = (1.0f - sqrtf(1.0f + reps * reps)) * 2.0f - 1.10f;
	float r_max_v = (1.0f - reps) * 2.0f - 1.10f;
	float v_span = ((1.0f - rmix) * 2.0f) + rmix * (r_max_v - r_min_v);
	/* 2nd-order bilinear interpolation remainder + ridge-crest concavity overshoot */
	float curv_k = (1.0f + rmix) * 7.5f;
	float ridge_k = rmix * 0.75f;

	float delta = 0.0f;
	int min_s = (int)c->min_shift;
	int max_s = (int)c->max_shift;
	if (max_s - min_s >= (int)CHAFF_SURF_MAX_OCTAVES)
		min_s = max_s - (int)CHAFF_SURF_MAX_OCTAVES + 1;

	for (int sh = max_s; sh >= min_s; sh--) {
		float wl = (float)(1u << (unsigned)sh);
		float inv_wl = 1.0f / wl;
		float e_curv = amp * curv_k * wh2_8 * (inv_wl * inv_wl);
		float e_ridge = amp * ridge_k * d_eff * inv_wl;
		float err = 1.25f * (e_curv + e_ridge);
		float max_d = amp * v_span;
		delta += (err < max_d) ? err : max_d;
		amp *= pers;
	}

	float g_lo = 0.0f, g_hi = 0.0f;
	chaff_surf_bounds(c, 0.0f, &g_lo, &g_hi);
	float r_lo = r_min - delta;
	float r_hi = r_max + delta;
	if (r_lo < g_lo) r_lo = g_lo;
	if (r_hi > g_hi) r_hi = g_hi;

	float z_lo = nd_field_hypsometry_f(r_lo, s->sea_bias_wu, c->base_amp,
	                                   s->max_elev_wu, s->min_elev_wu, NULL) - (float)ND_FIELD_FINE_AMP_BUDGET;
	float z_hi = nd_field_hypsometry_f(r_hi, s->sea_bias_wu, c->base_amp,
	                                   s->max_elev_wu, s->min_elev_wu, NULL) + (float)ND_FIELD_FINE_AMP_BUDGET;
	if (z_lo < s->min_elev_wu) z_lo = s->min_elev_wu;
	if (z_hi > s->max_elev_wu) z_hi = s->max_elev_wu;
	if (out_min_z) *out_min_z = z_lo;
	if (out_max_z) *out_max_z = z_hi;
}

/* ============================================================================
 * Thin Compatibility Wrappers (All Backed by the ONE Continuous chaff_surf_t)
 * ============================================================================ */

static inline int32_t
nd_field_room_hyp_coarse_step(uint16_t world, int32_t step_q16, int32_t rx, int32_t ry)
{
	const nd_field_surfaces_t *s = nd_field_get_surfaces(world);
	int32_t wx = 0, wy = 0;
	nd_field_room_center_world(rx, ry, &wx, &wy);
	float step_wu = (step_q16 > (256 << 16)) ? ((float)step_q16 * (1.0f / 65536.0f)) : ND_FIELD_COARSE_STEP_WU;
	chaff_eval_t ev = chaff_surf_eval_i32(&s->elev, wx, wy, step_wu);
	float h_wu = nd_field_hypsometry_f(ev.val, s->sea_bias_wu, s->elev.base_amp,
	                                   s->max_elev_wu, s->min_elev_wu, NULL);
	return nd_field_float_to_i32(h_wu);
}

static inline int32_t
nd_field_room_hyp_coarse(uint16_t world, int32_t rx, int32_t ry)
{
	return nd_field_room_hyp_coarse_step(world, 0, rx, ry);
}

static inline void
nd_field_room_hyp_coarse_4x(uint16_t world, int32_t step_q16,
                            const int32_t rx[4], const int32_t ry[4], int32_t out[4])
{
	const nd_field_surfaces_t *s = nd_field_get_surfaces(world);
	float step_wu = (step_q16 > (256 << 16)) ? ((float)step_q16 * (1.0f / 65536.0f)) : ND_FIELD_COARSE_STEP_WU;
	int32_t wx[4], wy[4];
	for (int k = 0; k < 4; k++)
		nd_field_room_center_world(rx[k], ry[k], &wx[k], &wy[k]);
	chaff_eval_t ev[4];
	chaff_surf_eval_i32_4x(&s->elev, wx, wy, step_wu, ev);
	for (int k = 0; k < 4; k++) {
		float h_wu = nd_field_hypsometry_f(ev[k].val, s->sea_bias_wu, s->elev.base_amp,
		                                   s->max_elev_wu, s->min_elev_wu, NULL);
		out[k] = nd_field_float_to_i32(h_wu);
	}
}

static inline void
nd_field_room_hyp_coarse_quad(uint16_t world, int32_t rx, int32_t ry, int32_t out[4])
{
	int32_t qx[4] = { rx, rx + 1, rx, rx + 1 };
	int32_t qy[4] = { ry, ry, ry + 1, ry + 1 };
	nd_field_room_hyp_coarse_4x(world, 0, qx, qy, out);
}

/* Physical slope-derived ruggedness metric in [0..255] from the ONE continuous surface.
 * Flat valley/crest regions -> 0; moderate rolling slopes -> 1..179; steeper slopes -> 180..255. */
static inline uint16_t
nd_field_slope_to_ruggedness_q8(float gx, float gy)
{
	float slope = hypotf(gx, gy);
	const float lo = 0.040f;
	const float hi = 0.090f;
	if (slope <= lo) return 0u;
	if (slope >= hi) return 255u;
	float t = (slope - lo) / (hi - lo);
	int32_t q = (int32_t)(t * 255.0f + 0.5f);
	if (q < 0) q = 0;
	if (q > 255) q = 255;
	return (uint16_t)q;
}

static inline uint16_t
nd_field_ruggedness_q8(uint16_t world, int32_t wx, int32_t wy)
{
	const nd_field_surfaces_t *s = nd_field_get_surfaces(world);
	chaff_eval_t ev = chaff_surf_eval_i32(&s->elev, wx, wy, 0.0f);
	float dh_draw = 0.0f;
	(void)nd_field_hypsometry_f(ev.val, s->sea_bias_wu, s->elev.base_amp,
	                            s->max_elev_wu, s->min_elev_wu, &dh_draw);
	return nd_field_slope_to_ruggedness_q8(ev.dx * dh_draw, ev.dy * dh_draw);
}

static inline void
nd_field_ruggedness_q8_4x(uint16_t world, const int32_t wx[4], const int32_t wy[4], uint16_t out[4])
{
	const nd_field_surfaces_t *s = nd_field_get_surfaces(world);
	chaff_eval_t ev[4];
	chaff_surf_eval_i32_4x(&s->elev, wx, wy, 0.0f, ev);
	for (int k = 0; k < 4; k++) {
		float dh_draw = 0.0f;
		(void)nd_field_hypsometry_f(ev[k].val, s->sea_bias_wu, s->elev.base_amp,
		                            s->max_elev_wu, s->min_elev_wu, &dh_draw);
		out[k] = nd_field_slope_to_ruggedness_q8(ev[k].dx * dh_draw, ev[k].dy * dh_draw);
	}
}

static inline int32_t
nd_field_elevation_step_q12_4(uint16_t world, int32_t step_q16, int32_t wx, int32_t wy,
                              int32_t *out_coarse, int32_t *out_fine)
{
	const nd_field_surfaces_t *s = nd_field_get_surfaces(world);
	float step_wu = (step_q16 > 0) ? ((float)step_q16 * (1.0f / 65536.0f)) : 0.0f;
	int32_t t_q4 = 0, c_q4 = 0, f_q4 = 0;
	nd_field_eval_elev_core(s, step_wu, wx, wy, &t_q4, &c_q4, &f_q4, NULL, NULL);
	if (out_coarse) *out_coarse = c_q4;
	if (out_fine)   *out_fine   = f_q4;
	return t_q4;
}

static inline int32_t
nd_field_elevation_fine_step_q12_4(uint16_t world, int32_t step_q16, int32_t wx, int32_t wy,
                                   int32_t *io_rug_q8)
{
	if (io_rug_q8 && *io_rug_q8 < 0)
		*io_rug_q8 = (int32_t)nd_field_ruggedness_q8(world, wx, wy);
	int32_t c_q4 = 0, f_q4 = 0;
	(void)nd_field_elevation_step_q12_4(world, step_q16, wx, wy, &c_q4, &f_q4);
	return f_q4;
}

static inline void
nd_field_elevation_fine_step_q12_4_4x(uint16_t world, int32_t step_q16,
                                      const int32_t wx[4], const int32_t wy[4],
                                      int32_t io_rug_q8[4], int32_t out_fine[4])
{
	if (io_rug_q8) {
		uint16_t r4[4];
		int need = 0;
		for (int k = 0; k < 4; k++) if (io_rug_q8[k] < 0) need = 1;
		if (need) {
			nd_field_ruggedness_q8_4x(world, wx, wy, r4);
			for (int k = 0; k < 4; k++)
				if (io_rug_q8[k] < 0) io_rug_q8[k] = (int32_t)r4[k];
		}
	}
	for (int k = 0; k < 4; k++) {
		int32_t c_q4 = 0, f_q4 = 0;
		(void)nd_field_elevation_step_q12_4(world, step_q16, wx[k], wy[k], &c_q4, &f_q4);
		out_fine[k] = f_q4;
	}
}

static inline int32_t
chaff_elevation_q12_4(uint16_t world, uint8_t lod, int32_t wx, int32_t wy,
                      int32_t *out_coarse, int32_t *out_fine)
{
	return nd_field_elevation_step_q12_4(world, nd_field_lod_to_step_q16(lod),
	                                     wx, wy, out_coarse, out_fine);
}

/* ============================================================================
 * Corolla Wind & Climate (Uses ONE Continuous Analytical Gradient)
 * ============================================================================ */
static inline int
nd_field_sample_corolla_wind(uint16_t world, int32_t wx, int32_t wy,
                             double time_ticks, corolla_wind_t *out_wind)
{
	const corolla_climate_model_t *cm = nd_field_world_climate_model(world);
	double u = 0.0, v = 0.0;
	nd_field_world_to_corolla_uv((double)wx, (double)wy, &u, &v);

	nd_field_sample_t fs = nd_field_sample(world, 0, wx, wy);
	double grad_u = (double)fs.grad_x * (double)(nd_field_get_room_w() * 2) * 0.01;
	double grad_v = -(double)fs.grad_y * (double)(nd_field_get_room_h() * 2) * 0.01;

	double sun_dir[3];
	nd_field_corolla_sun_dir(world, nd_field_get_sun_azimuth(),
	                         nd_field_get_season_turn(), sun_dir);
	return corolla_eval_wind(cm, u, v, grad_u, grad_v, sun_dir, time_ticks, out_wind);
}

static inline int
nd_field_sample_corolla_climate(uint16_t world, int32_t wx, int32_t wy,
                                double time_ticks, corolla_climate_t *out_clim)
{
	const corolla_climate_model_t *cm = nd_field_world_climate_model(world);
	double u = 0.0, v = 0.0;
	nd_field_world_to_corolla_uv((double)wx, (double)wy, &u, &v);

	nd_field_sample_t fs = nd_field_sample(world, 0, wx, wy);
	double grad_u = (double)fs.grad_x * (double)(nd_field_get_room_w() * 2) * 0.01;
	double grad_v = -(double)fs.grad_y * (double)(nd_field_get_room_h() * 2) * 0.01;

	double sun_dir[3];
	nd_field_corolla_sun_dir(world, nd_field_get_sun_azimuth(),
	                         nd_field_get_season_turn(), sun_dir);
	return corolla_eval_climate(cm, u, v, (double)fs.elevation, grad_u, grad_v,
	                            sun_dir, time_ticks, out_clim);
}

static inline void
nd_field_normalize_noise(const nd_field_sample_t *fs, uint16_t obits,
                         int32_t rx, int32_t ry,
                         uint32_t *out_he, uint32_t *out_w,
                         uint32_t *out_tm, uint32_t *out_cl)
{
	uint32_t w = nd_field_water_noise(obits);
	uint32_t rhash = nd_xxh32_u32((uint32_t)rx * 73856093u ^ (uint32_t)ry * 19349663u,
	                              (uint32_t)obits ^ 0x9E3779B9u);
	int64_t norm_he;
	if (fs->elevation <= 0) {
		int64_t min_mag = -(int64_t)nd_field_active_min_elev_wu();
		if (min_mag < 2000) min_mag = 2000;
		norm_he = (int64_t)w + ((int64_t)fs->elevation * (int64_t)w) / min_mag;
		if (norm_he < 0) norm_he = 0;
		if (norm_he > (int64_t)w) norm_he = (int64_t)w;
	} else {
		int64_t max_e = (int64_t)nd_field_active_max_elev_wu();
		norm_he = (int64_t)w + ((int64_t)fs->elevation * (int64_t)(NOISE_MAX - w)) / max_e;
		norm_he ^= (int64_t)(rhash & 0xFFFu);
		if (norm_he <= (int64_t)w) norm_he = (int64_t)w + 1 + (int64_t)(rhash & 0xFFu);
		if (norm_he > NOISE_MAX) norm_he = NOISE_MAX;
	}
	uint32_t tm = (uint32_t)(((int64_t)(fs->climate_temp - ND_FIELD_TEMP_MIN) * NOISE_MAX) /
	                         (ND_FIELD_TEMP_MAX - ND_FIELD_TEMP_MIN));
	tm ^= (rhash >> 12) & 0xFFFu;
	if (out_he) *out_he = (uint32_t)norm_he;
	if (out_w)  *out_w  = w;
	if (out_tm) *out_tm = tm;
	if (out_cl) *out_cl = fs->rain * ND_FIELD_RAIN_DIV;
}

/* ============================================================================
 * Shared Multi-Resolution Field Chunk Type & LRU Cache
 * ============================================================================ */
typedef struct {
	uint16_t world;
	uint8_t  lod;      /* 0 = room (server), 1 = 16 units, 2 = 4 units, 3 = 1 unit */
	int32_t  ox, oy;   /* origin: in rooms for lod 0; in world units for lod > 0 */
	uint16_t w, h;     /* width, height in samples */
	int16_t  *height;  /* surface elevation H(x, y) */
	uint8_t  *bio;     /* primary biome index */
	uint8_t  *bio2;    /* secondary biome index for blending */
	uint8_t  *blend;   /* blend factor: 0 = 100% bio, 255 = 100% bio2 */
	uint8_t  *depth;   /* water depth: max(0, W - H) */
} nd_field_chunk_t;

static inline void
nd_field_fill(nd_field_chunk_t *chunk)
{
	if (!chunk || !chunk->height) return;
	uint16_t w = chunk->w, h = chunk->h;
	int step_world = 1;
	if (chunk->lod == 1) step_world = 16;
	else if (chunk->lod == 2) step_world = 4;

	int32_t step_q16 = nd_field_lod_to_step_q16(chunk->lod);
	uint16_t sun_azimuth = nd_field_get_sun_azimuth();

	for (uint16_t r = 0; r < h; r++) {
		int32_t wy = (chunk->lod == 0)
			? (-(int32_t)(int16_t)(chunk->oy + r) * ND_FIELD_ROOM_H + (ND_FIELD_ROOM_H / 2))
			: (chunk->oy + (int32_t)r * step_world);
		size_t row_off = (size_t)r * w;
		for (uint16_t c = 0; c < w; c++) {
			int32_t wx = (chunk->lod == 0)
				? ((int32_t)(int16_t)(chunk->ox + c) * ND_FIELD_ROOM_W + (ND_FIELD_ROOM_W / 2))
				: (chunk->ox + (int32_t)c * step_world);
			nd_field_sample_t s = nd_field_sample_step_at_azimuth(
				chunk->world, chunk->lod, step_q16, wx, wy, sun_azimuth);
			size_t idx = row_off + c;
			chunk->height[idx] = nd_field_elevation_to_block(s.elevation_q12_4);
			if (chunk->bio)   chunk->bio[idx] = s.bio;
			if (chunk->bio2)  chunk->bio2[idx] = s.bio2;
			if (chunk->blend) chunk->blend[idx] = s.blend;
			if (chunk->depth) chunk->depth[idx] = (uint8_t)(s.depth > 255 ? 255 : s.depth);
		}
	}
}

#define ND_FIELD_CACHE_MAX_ENTRIES 64

typedef struct {
	nd_field_chunk_t chunk;
	uint32_t last_used_tick;
	uint8_t  state; /* 0 = free, 1 = ready, 2 = building */
	uint8_t  pinned;
	int16_t  *height_buf;
	uint8_t  *bio_buf;
	uint8_t  *bio2_buf;
	uint8_t  *blend_buf;
	uint8_t  *depth_buf;
	size_t   buf_capacity;
} nd_field_cache_entry_t;

typedef struct {
	uint32_t current_tick;
	uint16_t capacity;
	uint16_t count;
	nd_field_cache_entry_t entries[ND_FIELD_CACHE_MAX_ENTRIES];
	void *(*alloc_fn)(size_t size);
	void (*free_fn)(void *ptr);
} nd_field_cache_t;

static inline void
nd_field_cache_init(nd_field_cache_t *cache, uint16_t capacity,
                    void *(*alloc_fn)(size_t), void (*free_fn)(void *))
{
	if (!cache) return;
	memset(cache, 0, sizeof(*cache));
	cache->capacity = (capacity > ND_FIELD_CACHE_MAX_ENTRIES) ? ND_FIELD_CACHE_MAX_ENTRIES : capacity;
	cache->alloc_fn = alloc_fn ? alloc_fn : malloc;
	cache->free_fn = free_fn ? free_fn : free;
}

static inline void
nd_field_cache_destroy(nd_field_cache_t *cache)
{
	if (!cache || !cache->free_fn) return;
	for (uint16_t i = 0; i < cache->capacity; i++) {
		nd_field_cache_entry_t *e = &cache->entries[i];
		if (e->height_buf) cache->free_fn(e->height_buf);
		if (e->bio_buf)    cache->free_fn(e->bio_buf);
		if (e->bio2_buf)   cache->free_fn(e->bio2_buf);
		if (e->blend_buf)  cache->free_fn(e->blend_buf);
		if (e->depth_buf)  cache->free_fn(e->depth_buf);
	}
	memset(cache, 0, sizeof(*cache));
}

static inline const nd_field_chunk_t *
nd_field_get(nd_field_cache_t *cache, uint16_t world, uint8_t lod, int32_t ox, int32_t oy)
{
	if (!cache) return NULL;
	for (uint16_t i = 0; i < cache->capacity; i++) {
		nd_field_cache_entry_t *e = &cache->entries[i];
		if (e->state == 1 && e->chunk.world == world && e->chunk.lod == lod &&
		    e->chunk.ox == ox && e->chunk.oy == oy) {
			e->last_used_tick = cache->current_tick;
			return &e->chunk;
		}
	}
	return NULL;
}

static inline int
nd_field_request(nd_field_cache_t *cache, uint16_t world, uint8_t lod,
                 int32_t ox, int32_t oy, uint16_t w, uint16_t h)
{
	if (!cache || w == 0 || h == 0) return -1;
	for (uint16_t i = 0; i < cache->capacity; i++) {
		nd_field_cache_entry_t *e = &cache->entries[i];
		if (e->state != 0 && e->chunk.world == world && e->chunk.lod == lod &&
		    e->chunk.ox == ox && e->chunk.oy == oy) {
			e->last_used_tick = cache->current_tick;
			return i;
		}
	}

	int slot = -1;
	for (uint16_t i = 0; i < cache->capacity; i++) {
		if (cache->entries[i].state == 0) {
			slot = (int)i;
			break;
		}
	}
	if (slot < 0) {
		uint32_t oldest_tick = 0xffffffff;
		for (uint16_t i = 0; i < cache->capacity; i++) {
			if (!cache->entries[i].pinned && cache->entries[i].last_used_tick < oldest_tick) {
				oldest_tick = cache->entries[i].last_used_tick;
				slot = (int)i;
			}
		}
	}
	if (slot < 0) return -1;

	nd_field_cache_entry_t *e = &cache->entries[slot];
	size_t needed_samples = (size_t)w * h;
	if (e->buf_capacity < needed_samples) {
		if (e->height_buf) cache->free_fn(e->height_buf);
		if (e->bio_buf)    cache->free_fn(e->bio_buf);
		if (e->bio2_buf)   cache->free_fn(e->bio2_buf);
		if (e->blend_buf)  cache->free_fn(e->blend_buf);
		if (e->depth_buf)  cache->free_fn(e->depth_buf);

		e->height_buf = (int16_t *)cache->alloc_fn(needed_samples * sizeof(int16_t));
		e->bio_buf    = (uint8_t *)cache->alloc_fn(needed_samples * sizeof(uint8_t));
		e->bio2_buf   = (uint8_t *)cache->alloc_fn(needed_samples * sizeof(uint8_t));
		e->blend_buf  = (uint8_t *)cache->alloc_fn(needed_samples * sizeof(uint8_t));
		e->depth_buf  = (uint8_t *)cache->alloc_fn(needed_samples * sizeof(uint8_t));
		e->buf_capacity = needed_samples;
	}

	e->chunk.world  = world;
	e->chunk.lod    = lod;
	e->chunk.ox     = ox;
	e->chunk.oy     = oy;
	e->chunk.w      = w;
	e->chunk.h      = h;
	e->chunk.height = e->height_buf;
	e->chunk.bio    = e->bio_buf;
	e->chunk.bio2   = e->bio2_buf;
	e->chunk.blend  = e->blend_buf;
	e->chunk.depth  = e->depth_buf;
	e->state        = 2;
	e->last_used_tick = cache->current_tick;
	return slot;
}

static inline int
nd_field_pump(nd_field_cache_t *cache, int budget)
{
	if (!cache || budget <= 0) return 0;
	int built = 0;
	for (uint16_t i = 0; i < cache->capacity && built < budget; i++) {
		nd_field_cache_entry_t *e = &cache->entries[i];
		if (e->state == 2) {
			nd_field_fill(&e->chunk);
			e->state = 1;
			built++;
		}
	}
	return built;
}

static inline void
nd_field_pin_frame(nd_field_cache_t *cache)
{
	if (!cache) return;
	for (uint16_t i = 0; i < cache->capacity; i++)
		cache->entries[i].pinned = 0;
}

static inline void
nd_field_pin(nd_field_cache_t *cache, uint16_t world, uint8_t lod, int32_t ox, int32_t oy)
{
	if (!cache) return;
	for (uint16_t i = 0; i < cache->capacity; i++) {
		nd_field_cache_entry_t *e = &cache->entries[i];
		if (e->state != 0 && e->chunk.world == world && e->chunk.lod == lod &&
		    e->chunk.ox == ox && e->chunk.oy == oy) {
			e->pinned = 1;
			break;
		}
	}
}

static inline void
nd_field_forget(nd_field_cache_t *cache, uint16_t world)
{
	if (!cache) return;
	for (uint16_t i = 0; i < cache->capacity; i++) {
		if (cache->entries[i].chunk.world == world)
			cache->entries[i].state = 0;
	}
}

static inline void
nd_field_tick(nd_field_cache_t *cache)
{
	if (cache) cache->current_tick++;
}

#endif /* ND_FIELD_H */
