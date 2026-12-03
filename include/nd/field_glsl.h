#ifndef ND_FIELD_GLSL_H
#define ND_FIELD_GLSL_H

#include <ttypt/chaff_glsl.h>

/* ============================================================================
 * NeverDark Canonical Continuous World Field GLSL Snippets (<nd/field_glsl.h>)
 *
 * Thin wrapper around libchaff's ONE continuous multi-scale surface evaluator
 * (`CHAFF_GLSL_SURF_FN`) plus the exact C1 monotonic hypsometry derivative
 * mirroring `nd_field_hypsometry_f()` in <nd/field.h>.
 *
 * Zero duplicate noise stacks. Zero room-grid lattice code.
 * ============================================================================ */

#define ND_FIELD_GLSL_HYPSOMETRY_FN \
	"float nd_gpu_hypsometry_deriv_from_z(float z_wu, float base_amp, float max_e, float min_e) {\n" \
	"    float inv_scale = 1.0 / max(base_amp, 1.0);\n" \
	"    float me = (max_e > 1000.0) ? max_e : 144000.0;\n" \
	"    if (z_wu >= 0.0) {\n" \
	"        const float inv_land = 1.0 / 0.240;\n" \
	"        float knee = 0.72 * me;\n" \
	"        float head = me - knee;\n" \
	"        float z_uncap = z_wu;\n" \
	"        float dh_dz = 1.0;\n" \
	"        if (z_wu > knee) {\n" \
	"            float over_c = min(z_wu - knee, head * 0.995);\n" \
	"            float over = (head * over_c) / max(head - over_c, 1e-3);\n" \
	"            z_uncap = knee + over;\n" \
	"            float ratio = head / (head + over);\n" \
	"            dh_dz = ratio * ratio;\n" \
	"        }\n" \
	"        float y = z_uncap / me;\n" \
	"        float ul = clamp(pow(max(y, 1e-7) / 1.334, 0.36), 0.0, 2.5);\n" \
	"        for (int i = 0; i < 3; i++) {\n" \
	"            float f = (0.024 + (0.060 + 1.250 * ul) * ul) * ul - y;\n" \
	"            float df = 0.024 + (0.120 + 3.750 * ul) * ul;\n" \
	"            ul = max(0.0, ul - f / max(df, 0.01));\n" \
	"        }\n" \
	"        float dz_dul = me * (0.024 + (0.120 + 3.750 * ul) * ul);\n" \
	"        return dh_dz * dz_dul * inv_land * inv_scale;\n" \
	"    } else {\n" \
	"        const float inv_ocean = 1.0 / 0.720;\n" \
	"        float mm = (-min_e > 1000.0) ? (-min_e) : 144000.0;\n" \
	"        float c0 = (0.024 * 0.720 / 0.240) * (me / mm);\n" \
	"        float d_wu = -z_wu;\n" \
	"        float knee = 0.72 * mm;\n" \
	"        float head = mm - knee;\n" \
	"        float d_uncap = d_wu;\n" \
	"        float dh_dd = 1.0;\n" \
	"        if (d_wu > knee) {\n" \
	"            float over_c = min(d_wu - knee, head * 0.995);\n" \
	"            float over = (head * over_c) / max(head - over_c, 1e-3);\n" \
	"            d_uncap = knee + over;\n" \
	"            float ratio = head / (head + over);\n" \
	"            dh_dd = ratio * ratio;\n" \
	"        }\n" \
	"        float y = d_uncap / mm;\n" \
	"        float vo = clamp(pow(max(y, 1e-7) / 2.67, 0.40), 0.0, 2.5);\n" \
	"        for (int i = 0; i < 3; i++) {\n" \
	"            float f = (c0 + (1.15 + 1.45 * vo) * vo) * vo - y;\n" \
	"            float df = c0 + (2.30 + 4.35 * vo) * vo;\n" \
	"            vo = max(0.0, vo - f / max(df, 0.02));\n" \
	"        }\n" \
	"        float dd_dvo = mm * (c0 + (2.30 + 4.35 * vo) * vo);\n" \
	"        return dh_dd * dd_dvo * inv_ocean * inv_scale;\n" \
	"    }\n" \
	"}\n" \
	"vec3 nd_gpu_eval_surf_band(uvec4 u0, uvec4 u1, vec4 f0, vec4 f1,\n" \
	"                           vec2 worldPos, float fineStep, float coarseStep,\n" \
	"                           float texZ, vec2 texGrad, float maxElevWu, float minElevWu) {\n" \
	"    float dh_draw = nd_gpu_hypsometry_deriv_from_z(texZ, f0.y, maxElevWu, minElevWu);\n" \
	"    vec2 seedRawGrad = texGrad / max(dh_draw, 1e-4);\n" \
	"    vec3 band = chaff_eval_surf_band(worldPos, fineStep, coarseStep, seedRawGrad, u0, u1, f0, f1);\n" \
	"    return band * dh_draw;\n" \
	"}\n"

#define ND_FIELD_GLSL_CANONICAL_FN \
	CHAFF_GLSL_SURF_FN \
	ND_FIELD_GLSL_HYPSOMETRY_FN

#endif /* ND_FIELD_GLSL_H */
