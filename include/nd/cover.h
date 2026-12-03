#ifndef ND_COVER_H
#define ND_COVER_H

/*
 * nd/cover.h — Canonical Continuous Multi-Scale Ecological & Geological Cover Field.
 *
 * Pure C99, header-only, zero heap allocations, zero mesh/sprite/WebGL dependencies.
 * Built directly on libchaff `chaff_surf_t` and `<nd/field.h>` topographic/climate
 * primitives so CPU placement (server + client virgin room synthesis + Seven props)
 * and GPU terrain shading (all LOD tiers from walking distance to orbit) evaluate
 * the EXACT same continuous cover scalars:
 *
 *   - canopy       (0..1): woody tree-crown cover (treeline x moisture x slope x shelter x stand noise)
 *   - understory   (0..1): sunlit grass/herb cover (light-competed by canopy & suppressed by rockiness)
 *   - forest_floor (0..1): shaded duff/leaf-litter/moss floor revealed under closed canopy
 *   - talus        (0..1): cliff-foot & steep-slope gravity scree apron
 *   - outcrop      (0..1): convex ridge, cliff-face & thin-soil bedrock exposure
 *   - cobble       (0..1): riparian & rocky shoreline cobble bar
 *   - rockiness    (0..1): unified surface rock/scree cover = max(talus, outcrop, cobble * 0.85)
 *   - krummholz (0.35..1): treeline & steep-slope woody stature factor
 */

#include <stdint.h>
#include <string.h>
#include <math.h>

#if defined(__has_include) && __has_include("field.h")
#include "field.h"
#else
#include <nd/field.h>
#endif

#define ND_COVER_CANOPY_SEED_SALT 0x43414E50u /* 'CANP' */
#define ND_COVER_ROCK_SEED_SALT   0x524F434Bu /* 'ROCK' */

typedef struct {
	uint16_t     world;
	uint8_t      planet_bits;
	uint8_t      valid;
	uint32_t     epoch;
	chaff_surf_t canopy_surf; /* Multi-scale torus-periodic forest stand / glade noise */
	chaff_surf_t rock_surf;   /* Multi-scale torus-periodic rock province / outcrop noise */
} nd_cover_surfs_t;

/* Pure topographic + climate inputs (identical on CPU and GPU) */
typedef struct {
	float   elev_above_water; /* H - W in world units (45 wu = 1 m) */
	float   slope;            /* |grad H| in wu/wu */
	float   convexity;        /* >0 ridge/crest, <0 gully/foot-of-slope (approx [-1, +1]) */
	float   sea_temp;         /* Continuous sea-level climate temp */
	float   climate_temp;     /* Continuous local climate temp after lapse rate */
	float   rain_norm;        /* 0..1 continuous humidity */
	float   snowline_z;       /* Continuous equilibrium snowline altitude in wu */
	float   canopy_noise;     /* 0..1 from canopy_surf */
	float   rock_noise;       /* 0..1 from rock_surf */
	uint8_t bio;              /* Biome hint (only used for volcanic bedrock bias) */
} nd_cover_input_t;

/* Canonical physical cover scalars at (wx, wy) */
typedef struct {
	float canopy;       /* 0..1 woody tree-crown density */
	float understory;   /* 0..1 sunlit grass/herb density (light-competed) */
	float forest_floor; /* 0..1 shaded leaf-litter / needle-duff / moss exposure */
	float rockiness;    /* 0..1 combined surface rock/scree density */
	float talus;        /* 0..1 gravity scree / cliff-foot apron */
	float outcrop;      /* 0..1 convex ridge / thin-soil bedrock outcrop */
	float cobble;       /* 0..1 riparian / rocky shoreline cobble bar */
	float krummholz;    /* 0.35..1.0 alpine treeline & slope stature multiplier */
} nd_cover_sample_t;

/* Compact 4-byte packed cover summary for struct bio.raw[15] (tagged by bio.raw[14] == ND_COVER_BIO_MAGIC) */
#define ND_COVER_BIO_MAGIC 0xC07E0001u
#define ND_COVER_BIO_TAG_SLOT  14u
#define ND_COVER_BIO_DATA_SLOT 15u

typedef struct {
	uint8_t canopy_u8;  /* 0..255 -> canopy 0..1 */
	uint8_t rock_u8;    /* 0..255 -> rockiness 0..1 */
	uint8_t talus_u8;   /* 0..255 -> talus 0..1 */
	uint8_t cobble_u8;  /* 0..255 -> cobble 0..1 */
} nd_cover_packed_t;

static inline uint32_t
nd_cover_packed_to_u32(nd_cover_packed_t p)
{
	return (uint32_t)p.canopy_u8
	     | ((uint32_t)p.rock_u8 << 8u)
	     | ((uint32_t)p.talus_u8 << 16u)
	     | ((uint32_t)p.cobble_u8 << 24u);
}

static inline nd_cover_packed_t
nd_cover_packed_from_u32(uint32_t v)
{
	nd_cover_packed_t p;
	p.canopy_u8 = (uint8_t)(v & 0xFFu);
	p.rock_u8   = (uint8_t)((v >> 8u) & 0xFFu);
	p.talus_u8  = (uint8_t)((v >> 16u) & 0xFFu);
	p.cobble_u8 = (uint8_t)((v >> 24u) & 0xFFu);
	return p;
}

static inline float
nd_cover_clamp01(float x)
{
	return (x < 0.0f) ? 0.0f : ((x > 1.0f) ? 1.0f : x);
}

static inline float
nd_cover_smoothstep(float e0, float e1, float x)
{
	if (e1 <= e0)
		return (x >= e1) ? 1.0f : 0.0f;
	float t = (x - e0) / (e1 - e0);
	if (t <= 0.0f) return 0.0f;
	if (t >= 1.0f) return 1.0f;
	return t * t * (3.0f - 2.0f * t);
}

static inline void
nd_cover_build_surfaces(uint16_t world, uint8_t pbits, nd_cover_surfs_t *out)
{
	memset(out, 0, sizeof(*out));
	if (pbits < ND_FIELD_PLANET_BITS_MIN) pbits = ND_FIELD_PLANET_BITS_MIN;
	if (pbits > ND_FIELD_PLANET_BITS_MAX) pbits = ND_FIELD_PLANET_BITS_MAX;

	uint8_t bit_delta = (uint8_t)(pbits - ND_FIELD_PLANET_BITS_MIN);
	uint32_t base_seed = ND_FIELD_ELEV_SEED_BASE ^ ((uint32_t)world * 0x9E3779B1u);

	out->world       = world;
	out->planet_bits = pbits;
	out->epoch       = nd_field_get_planet_epoch();

	/* 1. Multi-scale forest belt / stand / copse / glade coherence:
	 *    max_shift = 20 + (bit_delta >> 1) (1,048,576 wu ~= 23.3 km belts at b=16, up to ~186 km at b=23),
	 *    min_shift =  9 (    512 wu ~= 11.4 m natural glade/clearing edges).
	 *    Calibrated spectrum (base_amp = 0.30, persistence = 0.70) keeps non-clipping contrast at
	 *    walking scale while remaining above Nyquist on orbital macro chunks (step >= 130,000 wu).
	 *    Torus period matches planetary elevation bit-for-bit. */
	out->canopy_surf.seed              = base_seed ^ ND_COVER_CANOPY_SEED_SALT;
	out->canopy_surf.warp_seed         = 0u;
	out->canopy_surf.max_shift         = (uint8_t)(20u + (bit_delta >> 1));
	out->canopy_surf.min_shift         = 9u;
	out->canopy_surf.warp_max_shift    = 0u;
	out->canopy_surf.warp_min_shift    = 0u;
	out->canopy_surf.period_base_shift = (uint8_t)(21u + bit_delta);
	out->canopy_surf.period_nx         = 5u;
	out->canopy_surf.period_ny         = 4u;
	out->canopy_surf.base_amp          = 0.30f;
	out->canopy_surf.persistence       = 0.70f;
	out->canopy_surf.warp_amp          = 0.0f;
	out->canopy_surf.ridge_mix         = 0.0f;
	out->canopy_surf.ridge_eps         = 0.06f;
	out->canopy_surf.slope_damp        = 0.0f;
	out->canopy_surf.flags             = CHAFF_SURF_FLAG_NO_WARP;

	/* 2. Multi-scale geological rock province / outcrop cluster coherence:
	 *    max_shift = 13 (8,192 wu ~= 182 m rock provinces / talus belts),
	 *    min_shift =  8 (  256 wu ~= 5.7 m local outcrop clusters). */
	out->rock_surf.seed              = base_seed ^ ND_COVER_ROCK_SEED_SALT;
	out->rock_surf.warp_seed         = 0u;
	out->rock_surf.max_shift         = 13u;
	out->rock_surf.min_shift         = 8u;
	out->rock_surf.warp_max_shift    = 0u;
	out->rock_surf.warp_min_shift    = 0u;
	out->rock_surf.period_base_shift = (uint8_t)(21u + bit_delta);
	out->rock_surf.period_nx         = 5u;
	out->rock_surf.period_ny         = 4u;
	out->rock_surf.base_amp          = 0.35f;
	out->rock_surf.persistence       = 0.55f;
	out->rock_surf.warp_amp          = 0.0f;
	out->rock_surf.ridge_mix         = 0.0f;
	out->rock_surf.ridge_eps         = 0.06f;
	out->rock_surf.slope_damp        = 0.0f;
	out->rock_surf.flags             = CHAFF_SURF_FLAG_NO_WARP;

	out->valid = 1u;
}

static inline const nd_cover_surfs_t *
nd_cover_get_surfaces(uint16_t world)
{
	static _CHAFF_TLS nd_cover_surfs_t s_cache[8];
	uint8_t pbits = nd_field_get_planet_bits();
	uint32_t epoch = nd_field_get_planet_epoch();
	nd_cover_surfs_t *slot = &s_cache[world & 7u];
	if (!slot->valid || slot->world != world || slot->planet_bits != pbits || slot->epoch != epoch) {
		nd_cover_build_surfaces(world, pbits, slot);
	}
	return slot;
}

static inline void
nd_cover_get_surfs(uint16_t world, chaff_surf_t *out_canopy, chaff_surf_t *out_rock)
{
	const nd_cover_surfs_t *cs = nd_cover_get_surfaces(world);
	if (out_canopy) *out_canopy = cs->canopy_surf;
	if (out_rock)   *out_rock   = cs->rock_surf;
}

/* Pure stateless physical cover evaluator (matched 1:1 by ND_COVER_GLSL_FN). */
static inline nd_cover_sample_t
nd_cover_eval(const nd_cover_input_t *in)
{
	nd_cover_sample_t out;
	memset(&out, 0, sizeof(out));
	out.krummholz = 1.0f;
	if (!in)
		return out;

	float elev = in->elev_above_water;
	float slope = (in->slope > 0.0f) ? in->slope : 0.0f;
	float conv = in->convexity;
	if (conv < -1.0f) conv = -1.0f;
	if (conv >  1.0f) conv =  1.0f;
	float concav = (conv < 0.0f) ? -conv : 0.0f;
	float pos_conv = (conv > 0.0f) ? conv : 0.0f;

	float rain = nd_cover_clamp01(in->rain_norm);
	float cnoise = nd_cover_clamp01(in->canopy_noise);
	float rnoise = nd_cover_clamp01(in->rock_noise);
	float snow_z = (in->snowline_z > 1550.0f) ? in->snowline_z : 1550.0f;
	float is_volc = (in->bio == BIOME_VOLCANIC) ? 1.0f : 0.0f;

	/* Shallow submerged cobble bar along nearshore seabed */
	if (elev <= 0.0f || in->bio == BIOME_WATER) {
		float sub_shore = nd_cover_smoothstep(-10.0f, 0.0f, elev);
		out.cobble = nd_cover_clamp01(sub_shore * nd_cover_smoothstep(0.38f, 0.78f, rnoise + slope * 0.50f) * 0.55f);
		out.rockiness = out.cobble * 0.85f;
		return out;
	}

	/* 1. Geological Rockiness: talus aprons, exposed bedrock outcrops, riparian cobble */
	float alpine_t = nd_cover_smoothstep(snow_z * 0.62f, snow_z * 1.02f, elev);
	float arid_t = 1.0f - nd_cover_smoothstep(0.10f, 0.32f, rain);
	float thin_soil = nd_cover_clamp01(alpine_t * 0.65f + arid_t * 0.25f + is_volc * 0.85f);

	/* 1a. Gravity talus / scree: moderate-to-steep slopes & concave slope toes */
	float slope_talus = nd_cover_smoothstep(0.18f, 0.48f, slope) *
	                    (1.0f - nd_cover_smoothstep(0.75f, 1.15f, slope) * 0.35f);
	float toe_boost = 0.55f + 0.65f * nd_cover_clamp01(concav * 1.8f);
	float talus = nd_cover_clamp01(slope_talus * toe_boost * (0.45f + 0.70f * rnoise) *
	                               (0.65f + 0.50f * thin_soil));

	/* 1b. Exposed bedrock outcrop: steep cliffs, convex ridges, thin-soil/volcanic provinces,
	 *     and localized rocky knoll pockets on rolling hillsides (driven by rock_surf peaks). */
	float ridge_rock = nd_cover_smoothstep(0.10f, 0.50f, pos_conv) *
	                   nd_cover_smoothstep(0.06f, 0.26f, slope);
	float cliff_rock = nd_cover_smoothstep(0.32f, 0.68f, slope);
	float prov_rock = thin_soil * nd_cover_smoothstep(0.46f, 0.82f, rnoise);
	float knoll_rock = nd_cover_smoothstep(0.46f, 0.70f, rnoise) *
	                   nd_cover_smoothstep(0.032f, 0.09f, slope);
	float outcrop_comb = ridge_rock * (0.55f + 0.65f * rnoise) + prov_rock * 0.85f + knoll_rock * 0.85f;
	float outcrop = nd_cover_clamp01((cliff_rock > outcrop_comb) ? cliff_rock : outcrop_comb);

	/* 1c. Riparian & rocky shoreline cobble bar (0..1m above waterline at 45 wu/m) */
	float shore_band = (1.0f - nd_cover_smoothstep(4.0f, 45.0f, elev)) *
	                   nd_cover_smoothstep(-4.0f, 0.2f, elev);
	float cobble = nd_cover_clamp01(shore_band *
	                                nd_cover_smoothstep(0.38f, 0.76f, rnoise + slope * 0.65f + thin_soil * 0.25f));

	float rock_max = (talus > outcrop) ? talus : outcrop;
	float cob_w = cobble * 0.85f;
	float rockiness = nd_cover_clamp01((rock_max > cob_w) ? rock_max : cob_w);

	/* 2. Woody Canopy Cover & Treeline Krummholz Stature */
	float temp_ok = nd_cover_smoothstep(-26.0f, -4.0f, in->climate_temp);
	float elev_ok = 1.0f - nd_cover_smoothstep(snow_z * 0.52f, snow_z * 0.84f, elev);
	float treeline = temp_ok * elev_ok;

	float moist_ok = nd_cover_smoothstep(0.12f, 0.44f, rain);
	float riparian_boost = (1.0f - nd_cover_smoothstep(4.0f, 28.0f, elev)) *
	                       nd_cover_smoothstep(0.8f, 3.0f, elev) * 0.22f * temp_ok;
	float eff_moist = nd_cover_clamp01(moist_ok + riparian_boost);

	float slope_ok = 1.0f - nd_cover_smoothstep(0.28f, 0.58f, slope);
	float shelter = -conv * 0.14f;
	if (shelter < -0.12f) shelter = -0.12f;
	if (shelter >  0.14f) shelter =  0.14f;
	float soil_ok = (1.0f - is_volc * 0.95f) * (1.0f - nd_cover_smoothstep(0.45f, 0.90f, outcrop) * 0.85f);
	float shore_tree = nd_cover_smoothstep(1.2f, 5.5f, elev);

	float stand_raw = nd_cover_clamp01(cnoise + shelter + riparian_boost + (moist_ok - 0.5f) * 0.32f);
	float stand_mask = nd_cover_smoothstep(0.26f, 0.74f, stand_raw);

	float canopy = nd_cover_clamp01(treeline * eff_moist * slope_ok * soil_ok * shore_tree * stand_mask);

	/* Krummholz stunting near alpine/polar treeline and on steep slopes */
	float alt_krumm = 0.42f + 0.58f * treeline;
	float slp_krumm = 1.0f - nd_cover_smoothstep(0.32f, 0.72f, slope) * 0.45f;
	float krumm = alt_krumm * slp_krumm;
	if (krumm < 0.35f) krumm = 0.35f;
	if (krumm > 1.0f)  krumm = 1.0f;

	/* 3. Light Competition: Forest Floor (duff/leaf-litter) vs Sunlit Understory (grass/herbs) */
	float forest_floor = nd_cover_clamp01(nd_cover_smoothstep(0.28f, 0.76f, canopy) *
	                                      (1.0f - rockiness * 0.75f));

	float shore_veg = nd_cover_smoothstep(1.0f, 4.5f, elev);
	float grass_slope = 1.0f - nd_cover_smoothstep(0.24f, 0.50f, slope);
	float grass_clim = nd_cover_smoothstep(-30.0f, -10.0f, in->climate_temp) *
	                   nd_cover_smoothstep(0.08f, 0.32f, rain);
	float shade_suppress = 1.0f - nd_cover_smoothstep(0.32f, 0.80f, canopy) * 0.86f;
	float rock_suppress = 1.0f - nd_cover_smoothstep(0.20f, 0.68f, rockiness);
	float understory = nd_cover_clamp01(shore_veg * grass_slope * grass_clim *
	                                    shade_suppress * rock_suppress * (1.0f - is_volc * 0.98f));

	out.canopy       = canopy;
	out.understory   = understory;
	out.forest_floor = forest_floor;
	out.rockiness    = rockiness;
	out.talus        = talus;
	out.outcrop      = outcrop;
	out.cobble       = cobble;
	out.krummholz    = krumm;
	return out;
}

/* Evaluate continuous cover sample directly from an existing nd_field_sample_t at (wx, wy). */
static inline nd_cover_sample_t
nd_cover_sample_from_field(uint16_t world, const nd_field_sample_t *fs,
                           int32_t wx, int32_t wy, float step_wu)
{
	nd_cover_sample_t zero;
	memset(&zero, 0, sizeof(zero));
	zero.krummholz = 1.0f;
	if (!fs)
		return zero;

	const nd_cover_surfs_t *cs = nd_cover_get_surfaces(world);
	chaff_eval_t cn = chaff_surf_eval_i32(&cs->canopy_surf, wx, wy, step_wu);
	chaff_eval_t rn = chaff_surf_eval_i32(&cs->rock_surf, wx, wy, step_wu);

	int32_t elev_rel_coarse = fs->coarse_elev - fs->water_level;
	int32_t sea_t_i = (int32_t)fs->climate_temp + nd_field_lapse_cool(elev_rel_coarse);
	if (sea_t_i < -32000) sea_t_i = -32000;
	if (sea_t_i >  32000) sea_t_i =  32000;
	int16_t sea_t = (int16_t)sea_t_i;
	float rain_norm = (ND_FIELD_RAIN_MAX > 0u)
	                ? nd_cover_clamp01((float)fs->rain / (float)ND_FIELD_RAIN_MAX)
	                : 0.5f;
	float snow_z = nd_field_snowline_z_wu(sea_t, fs->rain);
	float slope = sqrtf(fs->grad_x * fs->grad_x + fs->grad_y * fs->grad_y);
	/* Local convexity proxy from high-pass fine_elev = H - coarse_elev (normalized by 10 wu) */
	float conv = (float)fs->fine_elev * (1.0f / 10.0f);
	if (conv < -1.0f) conv = -1.0f;
	if (conv >  1.0f) conv =  1.0f;

	nd_cover_input_t in;
	in.elev_above_water = (float)(fs->elevation - fs->water_level);
	in.slope            = slope;
	in.convexity        = conv;
	in.sea_temp         = (float)sea_t;
	in.climate_temp     = (float)fs->climate_temp;
	in.rain_norm        = rain_norm;
	in.snowline_z       = snow_z;
	in.canopy_noise     = nd_cover_clamp01(0.5f + cn.val);
	in.rock_noise       = nd_cover_clamp01(0.5f + rn.val);
	in.bio              = fs->bio;
	return nd_cover_eval(&in);
}

static inline nd_cover_sample_t
nd_cover_sample(uint16_t world, int32_t wx, int32_t wy, float step_wu)
{
	nd_field_sample_t fs = nd_field_sample_step_f(world, step_wu, wx, wy);
	return nd_cover_sample_from_field(world, &fs, wx, wy, step_wu);
}

static inline uint8_t
nd_cover_f_to_u8(float v)
{
	if (v <= 0.0f) return 0u;
	if (v >= 1.0f) return 255u;
	return (uint8_t)(v * 255.0f + 0.5f);
}

static inline nd_cover_packed_t
nd_cover_pack(const nd_cover_sample_t *s)
{
	nd_cover_packed_t p = { 0u, 0u, 0u, 0u };
	if (!s) return p;
	p.canopy_u8 = nd_cover_f_to_u8(s->canopy);
	p.rock_u8   = nd_cover_f_to_u8(s->rockiness);
	p.talus_u8  = nd_cover_f_to_u8(s->talus);
	p.cobble_u8 = nd_cover_f_to_u8(s->cobble);
	return p;
}

/* 1:1 GLSL ES 3.00 mirror of nd_cover_eval() (verified < 1e-4 vs CPU in unit tests).
 * Returns vec4(canopy, understory, forest_floor, rockiness) and writes out vec4(talus, outcrop, cobble, krummholz). */
#define ND_COVER_GLSL_FN \
	"vec4 nd_eval_cover(float elev, float slope, float conv, float climateTemp, float rainNorm,\n" \
	"                   float snowZ, float cnoise, float rnoise, float isVolc, out vec4 outGeo) {\n" \
	"    outGeo = vec4(0.0, 0.0, 0.0, 1.0);\n" \
	"    float slp = max(0.0, slope);\n" \
	"    float cv = clamp(conv, -1.0, 1.0);\n" \
	"    float concav = max(0.0, -cv);\n" \
	"    float posConv = max(0.0, cv);\n" \
	"    float rain = clamp(rainNorm, 0.0, 1.0);\n" \
	"    float cn = clamp(cnoise, 0.0, 1.0);\n" \
	"    float rn = clamp(rnoise, 0.0, 1.0);\n" \
	"    float sz = max(snowZ, 1550.0);\n" \
	"    if (elev <= 0.0) {\n" \
	"        float subShore = smoothstep(-10.0, 0.0, elev);\n" \
	"        float cob = clamp(subShore * smoothstep(0.38, 0.78, rn + slp * 0.50) * 0.55, 0.0, 1.0);\n" \
	"        outGeo = vec4(0.0, 0.0, cob, 1.0);\n" \
	"        return vec4(0.0, 0.0, 0.0, cob * 0.85);\n" \
	"    }\n" \
	"    float alpineT = smoothstep(sz * 0.62, sz * 1.02, elev);\n" \
	"    float aridT = 1.0 - smoothstep(0.10, 0.32, rain);\n" \
	"    float thinSoil = clamp(alpineT * 0.65 + aridT * 0.25 + isVolc * 0.85, 0.0, 1.0);\n" \
	"    float slopeTalus = smoothstep(0.18, 0.48, slp) * (1.0 - smoothstep(0.75, 1.15, slp) * 0.35);\n" \
	"    float toeBoost = 0.55 + 0.65 * clamp(concav * 1.8, 0.0, 1.0);\n" \
	"    float talus = clamp(slopeTalus * toeBoost * (0.45 + 0.70 * rn) * (0.65 + 0.50 * thinSoil), 0.0, 1.0);\n" \
	"    float ridgeRock = smoothstep(0.10, 0.50, posConv) * smoothstep(0.06, 0.26, slp);\n" \
	"    float cliffRock = smoothstep(0.32, 0.68, slp);\n" \
	"    float provRock = thinSoil * smoothstep(0.46, 0.82, rn);\n" \
	"    float knollRock = smoothstep(0.46, 0.70, rn) * smoothstep(0.032, 0.09, slp);\n" \
	"    float outcrop = clamp(max(cliffRock, ridgeRock * (0.55 + 0.65 * rn) + provRock * 0.85 + knollRock * 0.85), 0.0, 1.0);\n" \
	"    float shoreBand = (1.0 - smoothstep(4.0, 45.0, elev)) * smoothstep(-4.0, 0.2, elev);\n" \
	"    float cobble = clamp(shoreBand * smoothstep(0.38, 0.76, rn + slp * 0.65 + thinSoil * 0.25), 0.0, 1.0);\n" \
	"    float rockiness = clamp(max(max(talus, outcrop), cobble * 0.85), 0.0, 1.0);\n" \
	"    float tempOk = smoothstep(-26.0, -4.0, climateTemp);\n" \
	"    float elevOk = 1.0 - smoothstep(sz * 0.52, sz * 0.84, elev);\n" \
	"    float treeline = tempOk * elevOk;\n" \
	"    float moistOk = smoothstep(0.12, 0.44, rain);\n" \
	"    float ripBoost = (1.0 - smoothstep(4.0, 28.0, elev)) * smoothstep(0.8, 3.0, elev) * 0.22 * tempOk;\n" \
	"    float effMoist = clamp(moistOk + ripBoost, 0.0, 1.0);\n" \
	"    float slopeOk = 1.0 - smoothstep(0.28, 0.58, slp);\n" \
	"    float shelter = clamp(-cv * 0.14, -0.12, 0.14);\n" \
	"    float soilOk = (1.0 - isVolc * 0.95) * (1.0 - smoothstep(0.45, 0.90, outcrop) * 0.85);\n" \
	"    float shoreTree = smoothstep(1.2, 5.5, elev);\n" \
	"    float standRaw = clamp(cn + shelter + ripBoost + (moistOk - 0.5) * 0.32, 0.0, 1.0);\n" \
	"    float standMask = smoothstep(0.26, 0.74, standRaw);\n" \
	"    float canopy = clamp(treeline * effMoist * slopeOk * soilOk * shoreTree * standMask, 0.0, 1.0);\n" \
	"    float krumm = clamp((0.42 + 0.58 * treeline) * (1.0 - smoothstep(0.32, 0.72, slp) * 0.45), 0.35, 1.0);\n" \
	"    float forestFloor = clamp(smoothstep(0.28, 0.76, canopy) * (1.0 - rockiness * 0.75), 0.0, 1.0);\n" \
	"    float shoreVeg = smoothstep(1.0, 4.5, elev);\n" \
	"    float grassSlope = 1.0 - smoothstep(0.24, 0.50, slp);\n" \
	"    float grassClim = smoothstep(-30.0, -10.0, climateTemp) * smoothstep(0.08, 0.32, rain);\n" \
	"    float shadeSup = 1.0 - smoothstep(0.32, 0.80, canopy) * 0.86;\n" \
	"    float rockSup = 1.0 - smoothstep(0.20, 0.68, rockiness);\n" \
	"    float understory = clamp(shoreVeg * grassSlope * grassClim * shadeSup * rockSup * (1.0 - isVolc * 0.98), 0.0, 1.0);\n" \
	"    outGeo = vec4(talus, outcrop, cobble, krumm);\n" \
	"    return vec4(canopy, understory, forestFloor, rockiness);\n" \
	"}\n"

#endif /* !ND_COVER_H */
