#pragma once
/* Personal history and first-launch records can have no overlap. Each
 * successful base PSO may also require one multisample variant. */
#define TP_PSO_LIMIT 96
#define TP_PSO_PLAN_LIMIT 128
#define TP_PSO_WARM_CAPACITY (TP_PSO_LIMIT + TP_PSO_PLAN_LIMIT)
