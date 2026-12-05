/* art_traffic.c - the eight traffic vehicles: small car, estate, van, pickup, coach, box truck, articulated truck, taxi-like
 * saloon.  Same section tables as the race cars (see art.h and art_car.c), blockier, 160 to 300 triangles each.  All colours
 * are plain invented schemes: no operator liveries, no logos, no words.
 */
#include "art.h"

#define SEC(z, ws, ys, wf, yf, wb, yb, wr, yr) { z, ws, ys, wf, yf, wb, yb, wr, yr, 0 }
#define SECH(z, ws, ys, wf, yf, wb, yb, wr, yr) { z, ws, ys, wf, yf, wb, yb, wr, yr, 1 }
#define P(b, s, a, r, m) { 0x##b, 0x##s, 0x##a, 0x##r, m }

static const VDef TRAF[] = {
    { /* 0 Mite: small city car */
      .name = "Mite", .cls = 0, .style = ASTYLE_CAR, .lay = &ART_LAY_SMALL, .nsec = 9,
      .sec = { SEC(-1.70f, 0.42f, 0.30f, 0.50f, 0.42f, 0.46f, 0.56f, 0.36f, 0.60f), SEC(-1.58f, 0.62f, 0.22f, 0.72f, 0.40f, 0.68f, 0.66f, 0.52f, 0.74f),
               SEC(-1.10f, 0.70f, 0.19f, 0.78f, 0.42f, 0.75f, 0.72f, 0.58f, 0.78f), SEC(-0.60f, 0.70f, 0.19f, 0.78f, 0.43f, 0.75f, 0.78f, 0.60f, 0.84f),
               SEC(-0.10f, 0.70f, 0.19f, 0.78f, 0.44f, 0.75f, 0.82f, 0.55f, 1.40f), SEC(0.80f, 0.70f, 0.19f, 0.78f, 0.44f, 0.75f, 0.84f, 0.53f, 1.41f),
               SEC(1.45f, 0.69f, 0.20f, 0.77f, 0.45f, 0.74f, 0.88f, 0.56f, 0.96f), SEC(1.62f, 0.66f, 0.22f, 0.75f, 0.45f, 0.72f, 0.86f, 0.55f, 0.92f),
               SEC(1.70f, 0.50f, 0.26f, 0.66f, 0.44f, 0.60f, 0.84f, 0.46f, 0.90f) },
      .s_cowl = 3, .s_roof_f = 4, .s_roof_r = 5, .s_boot = 6, .bonnet0 = 1, .bonnet1 = 3, .boot0 = 6, .boot1 = 7, .door0 = 3, .door1 = 5,
      .wheel_r = 0.27f, .wheel_w = 0.17f, .nax = 2, .axz = { -0.98f, 0.98f }, .axx = { 0.71f, 0.71f }, .wseg = 8,
      .hl = { 0.46f, 0.50f, -1.68f }, .tl = { 0.50f, 0.68f, 1.69f }, .lamp_w = 0.24f, .lamp_h = 0.22f, .wing = 0, .num = 0, .nvar = 2,
      .var = { P(E2D14A, 1E2230, 1E2230, 0, 0), P(6BA7D9, F2F0E8, 1E3350, 0, 0), P(C9532F, F2F0E8, 3A1A12, 0, 0) },
      .rim_style = 1, .exh_x = 0.30f, .lod1_sec = { 1, 3, 4, 5, 7, -1 }, .glass_dark = 1, .crisp = 0, .mirrors = 1,
      .tl_style = 1, .hl_style = 1, .crown = 0.03f, .exh_r = 0.035f, .grille = 3, .tail_dark = 0.10f },
    { /* 1 Hauler: estate car with a long roof and a near-vertical tailgate */
      .name = "Hauler", .cls = 1, .style = ASTYLE_CAR, .lay = &ART_LAY_SMALL, .nsec = 9,
      .sec = { SEC(-2.30f, 0.50f, 0.30f, 0.58f, 0.42f, 0.54f, 0.56f, 0.40f, 0.62f), SEC(-2.16f, 0.76f, 0.20f, 0.86f, 0.40f, 0.82f, 0.68f, 0.62f, 0.76f),
               SEC(-1.65f, 0.81f, 0.18f, 0.90f, 0.42f, 0.87f, 0.74f, 0.68f, 0.81f), SEC(-1.00f, 0.82f, 0.18f, 0.90f, 0.44f, 0.87f, 0.80f, 0.70f, 0.86f),
               SEC(-0.50f, 0.82f, 0.18f, 0.90f, 0.45f, 0.87f, 0.84f, 0.62f, 1.42f), SEC(1.85f, 0.82f, 0.18f, 0.90f, 0.45f, 0.87f, 0.86f, 0.62f, 1.43f),
               SEC(2.12f, 0.80f, 0.20f, 0.88f, 0.46f, 0.85f, 0.90f, 0.64f, 1.14f), SEC(2.22f, 0.76f, 0.22f, 0.86f, 0.46f, 0.82f, 0.90f, 0.62f, 0.98f),
               SEC(2.30f, 0.62f, 0.26f, 0.80f, 0.45f, 0.74f, 0.88f, 0.54f, 0.96f) },
      .s_cowl = 3, .s_roof_f = 4, .s_roof_r = 5, .s_boot = 6, .bonnet0 = 1, .bonnet1 = 3, .boot0 = 6, .boot1 = 7, .door0 = 3, .door1 = 5,
      .wheel_r = 0.30f, .wheel_w = 0.20f, .nax = 2, .axz = { -1.36f, 1.38f }, .axx = { 0.80f, 0.80f }, .wseg = 8,
      .hl = { 0.60f, 0.52f, -2.28f }, .tl = { 0.62f, 0.80f, 2.29f }, .lamp_w = 0.20f, .lamp_h = 0.42f, .wing = 0, .num = 0, .nvar = 2,
      .var = { P(7B8C5A, E9E6DA, 2C3622, 0, 0), P(D9D4C7, 6A4B2A, 2A2A2E, 0, 1), P(8F3A3A, F2EEE2, 2A1010, 0, 0) },
      .rim_style = 0, .exh_x = 0.40f, .lod1_sec = { 1, 3, 4, 5, 7, -1 }, .glass_dark = 1, .crisp = 0, .mirrors = 1,
      .tl_style = 4, .hl_style = 0, .crown = 0.025f, .exh_r = 0.040f, .grille = 1, .tail_dark = 0.14f, .hmsl = 1 },
    { /* 2 Carrier: panel van */
      .name = "Carrier", .cls = 2, .style = ASTYLE_VAN, .lay = &ART_LAY_SMALL, .nsec = 9,
      .sec = { SEC(-2.60f, 0.62f, 0.34f, 0.72f, 0.48f, 0.68f, 0.72f, 0.54f, 0.80f), SEC(-2.46f, 0.92f, 0.24f, 1.00f, 0.46f, 0.97f, 0.92f, 0.80f, 1.02f),
               SEC(-1.75f, 0.94f, 0.24f, 1.00f, 0.50f, 0.98f, 1.06f, 0.86f, 1.22f), SEC(-1.30f, 0.94f, 0.24f, 1.00f, 0.52f, 0.98f, 1.12f, 0.88f, 1.32f),
               SEC(-0.55f, 0.94f, 0.24f, 1.00f, 0.52f, 0.98f, 1.14f, 0.88f, 2.28f), SEC(2.38f, 0.94f, 0.24f, 1.00f, 0.52f, 0.98f, 1.14f, 0.88f, 2.30f),
               SEC(2.52f, 0.92f, 0.26f, 0.99f, 0.52f, 0.97f, 1.12f, 0.86f, 2.24f), SEC(2.58f, 0.90f, 0.30f, 0.97f, 0.52f, 0.95f, 1.00f, 0.84f, 2.10f),
               SEC(2.60f, 0.86f, 0.34f, 0.92f, 0.52f, 0.90f, 0.96f, 0.80f, 1.90f) },
      .s_cowl = 3, .s_roof_f = 4, .s_roof_r = 5, .s_boot = 6, .bonnet0 = 1, .bonnet1 = 3, .boot0 = -1, .boot1 = -1, .door0 = 3, .door1 = 4,
      .wheel_r = 0.33f, .wheel_w = 0.23f, .nax = 2, .axz = { -1.65f, 1.65f }, .axx = { 0.90f, 0.90f }, .wseg = 8,
      .hl = { 0.72f, 0.66f, -2.54f }, .tl = { 0.76f, 0.95f, 2.56f }, .lamp_w = 0.20f, .lamp_h = 0.46f, .wing = 0, .num = 0, .nvar = 2,
      .var = { P(EDEDEA, 2A64C8, 2A64C8, 0, 5), P(D9A441, 2A2A2E, 2A2A2E, 0, 5), P(4B6C8F, F0EFE8, F0EFE8, 0, 2) },
      .rim_style = 4, .exh_x = 0.50f, .lod1_sec = { 1, 3, 4, 5, 7, -1 }, .glass_dark = 1, .crisp = 1, .mirrors = 1, .glass_end = -0.62f,
      .tl_style = 4, .hl_style = 0, .crown = 0.012f, .exh_r = 0.040f, .grille = 1, .rear_glass = 1, .tail_dark = 0.22f },
    { /* 3 Ranger: pickup with an open bed (painted: the bed is a flat liner between raised walls) */
      .name = "Ranger", .cls = 3, .style = ASTYLE_PICKUP, .lay = &ART_LAY_SMALL, .nsec = 9,
      .sec = { SEC(-2.65f, 0.58f, 0.34f, 0.68f, 0.48f, 0.64f, 0.66f, 0.50f, 0.72f), SEC(-2.50f, 0.86f, 0.24f, 0.96f, 0.46f, 0.92f, 0.80f, 0.70f, 0.90f),
               SEC(-1.70f, 0.90f, 0.22f, 0.98f, 0.48f, 0.95f, 0.96f, 0.76f, 1.04f), SEC(-0.95f, 0.90f, 0.22f, 0.98f, 0.52f, 0.95f, 1.02f, 0.78f, 1.10f),
               SEC(-0.35f, 0.90f, 0.22f, 0.98f, 0.53f, 0.95f, 1.04f, 0.68f, 1.62f), SEC(0.25f, 0.90f, 0.22f, 0.98f, 0.53f, 0.95f, 1.06f, 0.68f, 1.62f),
               SEC(0.65f, 0.90f, 0.22f, 0.98f, 0.54f, 0.95f, 1.04f, 0.90f, 1.02f), SEC(2.52f, 0.88f, 0.24f, 0.97f, 0.54f, 0.94f, 1.04f, 0.90f, 1.02f),
               SEC(2.65f, 0.70f, 0.30f, 0.84f, 0.52f, 0.80f, 1.00f, 0.72f, 1.00f) },
      .s_cowl = 3, .s_roof_f = 4, .s_roof_r = 5, .s_boot = 6, .bonnet0 = 1, .bonnet1 = 3, .boot0 = -1, .boot1 = -1, .door0 = 3, .door1 = 5,
      .wheel_r = 0.36f, .wheel_w = 0.25f, .nax = 2, .axz = { -1.65f, 1.58f }, .axx = { 0.88f, 0.88f }, .wseg = 8,
      .hl = { 0.70f, 0.62f, -2.58f }, .tl = { 0.74f, 0.82f, 2.60f }, .lamp_w = 0.22f, .lamp_h = 0.28f, .wing = 0, .num = 0, .nvar = 2,
      .var = { P(B04A2B, F0EBDD, 2A1A12, 0, 0), P(3C5E8C, E8E6E0, 1C2C44, 0, 0), P(C9C7BE, 2F4B2F, 2F4B2F, 0, 2) },
      .rim_style = 4, .exh_x = 0.45f, .lod1_sec = { 1, 3, 4, 5, 7, -1 }, .glass_dark = 1, .crisp = 1, .mirrors = 1, .glass_end = 0.55f,
      .tl_style = 0, .hl_style = 0, .crown = 0.012f, .exh_r = 0.045f, .grille = 2, .tail_dark = 0.18f },
    { /* 4 Coach: bus */
      .name = "Coach", .cls = 4, .style = ASTYLE_BUS, .lay = &ART_LAY_BIG, .nsec = 7,
      .sec = { SEC(-5.50f, 0.95f, 0.45f, 1.05f, 0.60f, 1.02f, 1.00f, 0.90f, 1.05f), SEC(-5.35f, 1.20f, 0.35f, 1.25f, 0.55f, 1.25f, 1.10f, 1.15f, 2.85f),
               SEC(-4.40f, 1.20f, 0.35f, 1.25f, 0.55f, 1.25f, 1.10f, 1.15f, 3.00f), SEC(-3.00f, 1.20f, 0.35f, 1.25f, 0.55f, 1.25f, 1.10f, 1.15f, 3.10f),
               SEC(4.20f, 1.20f, 0.35f, 1.25f, 0.55f, 1.25f, 1.10f, 1.15f, 3.10f), SEC(5.35f, 1.20f, 0.35f, 1.25f, 0.55f, 1.25f, 1.10f, 1.15f, 3.00f),
               SEC(5.50f, 0.95f, 0.45f, 1.05f, 0.60f, 1.02f, 1.00f, 0.90f, 1.40f) },
      .s_cowl = 2, .s_roof_f = 3, .s_roof_r = 4, .s_boot = 5, .bonnet0 = -1, .bonnet1 = -1, .boot0 = -1, .boot1 = -1, .door0 = 2, .door1 = 3,
      .wheel_r = 0.50f, .wheel_w = 0.34f, .nax = 2, .axz = { -3.70f, 3.40f }, .axx = { 1.02f, 1.02f }, .wseg = 8,
      .hl = { 0.85f, 0.75f, -5.45f }, .tl = { 0.85f, 0.95f, 5.45f }, .lamp_w = 0.34f, .lamp_h = 0.50f, .wing = 0, .num = 0, .nvar = 2,
      .var = { P(F0EFE8, 1E7BC2, 1E7BC2, 0, 5), P(E5C92A, 22262E, 22262E, 0, 5) },
      .rim_style = 4, .exh_x = 0.0f, .lod1_sec = { 0, 2, 3, 4, 6, -1 }, .glass_dark = 1, .crisp = 1, .mirrors = 0, .glass_end = 4.6f,
      .tl_style = 4, .hl_style = 0, .crown = 0.02f, .grille = 2, .tail_dark = 0.45f },
    { /* 5 Cargo: box truck */
      .name = "Cargo", .cls = 5, .style = ASTYLE_BOX, .lay = &ART_LAY_BIG, .nsec = 9,
      .sec = { SEC(-3.75f, 0.80f, 0.40f, 0.90f, 0.55f, 0.88f, 1.00f, 0.75f, 1.15f), SEC(-3.62f, 1.00f, 0.32f, 1.10f, 0.55f, 1.06f, 1.15f, 0.90f, 1.35f),
               SEC(-3.10f, 1.02f, 0.32f, 1.10f, 0.56f, 1.08f, 1.30f, 0.95f, 1.55f), SEC(-2.85f, 1.02f, 0.32f, 1.10f, 0.56f, 1.08f, 1.40f, 0.95f, 1.60f),
               SEC(-2.45f, 1.02f, 0.32f, 1.10f, 0.58f, 1.08f, 1.45f, 0.95f, 2.45f), SEC(-1.40f, 1.02f, 0.32f, 1.10f, 0.58f, 1.08f, 1.45f, 0.95f, 2.45f),
               SECH(-1.30f, 1.05f, 0.40f, 1.15f, 0.58f, 1.15f, 1.45f, 1.10f, 3.20f), SEC(3.65f, 1.05f, 0.40f, 1.15f, 0.58f, 1.15f, 1.45f, 1.10f, 3.20f),
               SEC(3.75f, 0.95f, 0.42f, 1.05f, 0.60f, 1.00f, 1.40f, 0.90f, 2.90f) },
      .s_cowl = 3, .s_roof_f = 4, .s_roof_r = 5, .s_boot = 6, .bonnet0 = -1, .bonnet1 = -1, .boot0 = -1, .boot1 = -1, .door0 = 3, .door1 = 5,
      .wheel_r = 0.50f, .wheel_w = 0.34f, .nax = 2, .axz = { -2.70f, 2.45f }, .axx = { 1.00f, 1.00f }, .wseg = 8,
      .hl = { 0.78f, 0.70f, -3.68f }, .tl = { 0.85f, 0.95f, 3.70f }, .lamp_w = 0.28f, .lamp_h = 0.46f, .wing = 0, .num = 0, .nvar = 2,
      .var = { P(E9A22B, 1B3A6B, F2F0E8, 0, 5), P(3C7D4A, 1B1B1F, E7E4D8, 0, 5), P(B5352A, B5352A, DADFE4, 0, 5) },
      .rim_style = 4, .exh_x = 0.0f, .lod1_sec = { 0, 2, 3, 5, 7, -1 }, .glass_dark = 1, .crisp = 1, .mirrors = 0, .glass_end = -1.5f,
      .tl_style = 4, .hl_style = 0, .crown = 0.015f, .grille = 2, .rear_glass = 1, .tail_dark = 0.45f },
    { /* 6 Mover: tractor unit and long trailer */
      .name = "Mover", .cls = 6, .style = ASTYLE_TRAILER, .lay = &ART_LAY_BIG, .nsec = 7,
      .sec = { SEC(-7.25f, 0.80f, 0.45f, 0.92f, 0.60f, 0.90f, 1.10f, 0.80f, 1.25f), SEC(-7.10f, 1.00f, 0.35f, 1.10f, 0.58f, 1.06f, 1.45f, 0.92f, 1.62f),
               SEC(-6.50f, 1.02f, 0.35f, 1.10f, 0.60f, 1.08f, 1.50f, 0.96f, 2.60f), SEC(-5.00f, 1.02f, 0.35f, 1.10f, 0.60f, 1.08f, 1.55f, 0.96f, 2.60f),
               SECH(-4.90f, 1.10f, 0.85f, 1.20f, 1.00f, 1.20f, 1.60f, 1.15f, 3.60f), SEC(7.05f, 1.10f, 0.85f, 1.20f, 1.00f, 1.20f, 1.60f, 1.15f, 3.60f),
               SEC(7.25f, 1.00f, 0.88f, 1.10f, 1.00f, 1.05f, 1.55f, 0.95f, 3.30f) },
      .s_cowl = 1, .s_roof_f = 2, .s_roof_r = 3, .s_boot = 4, .bonnet0 = -1, .bonnet1 = -1, .boot0 = -1, .boot1 = -1, .door0 = 1, .door1 = 3,
      .wheel_r = 0.50f, .wheel_w = 0.34f, .nax = 3, .axz = { -6.30f, -4.00f, 5.40f }, .axx = { 1.00f, 1.00f, 1.00f }, .wseg = 8,
      .hl = { 0.80f, 0.72f, -7.20f }, .tl = { 0.90f, 1.20f, 7.20f }, .lamp_w = 0.30f, .lamp_h = 0.40f, .wing = 0, .num = 0, .nvar = 2,
      .var = { P(C9362E, 1B1B1F, E6E7E9, 0, 5), P(2F5FA6, F0EAD6, F0EAD6, 0, 5) },
      .rim_style = 4, .exh_x = 0.0f, .lod1_sec = { 0, 2, 3, 4, 6, -1 }, .glass_dark = 1, .crisp = 1, .mirrors = 0, .glass_end = -5.4f,
      .tl_style = 4, .hl_style = 0, .crown = 0.015f, .grille = 2, .rear_glass = 1, .tail_dark = 0.80f },
    { /* 7 Cabby: taxi-like saloon, teal and cream, roof sign */
      .name = "Cabby", .cls = 1, .style = ASTYLE_TAXI, .lay = &ART_LAY_SMALL, .nsec = 9,
      .sec = { SEC(-2.25f, 0.52f, 0.28f, 0.62f, 0.40f, 0.58f, 0.54f, 0.44f, 0.58f), SEC(-2.12f, 0.78f, 0.20f, 0.89f, 0.40f, 0.85f, 0.70f, 0.64f, 0.76f),
               SEC(-1.35f, 0.82f, 0.18f, 0.91f, 0.42f, 0.88f, 0.78f, 0.68f, 0.84f), SEC(-0.60f, 0.82f, 0.18f, 0.91f, 0.44f, 0.88f, 0.83f, 0.70f, 0.88f),
               SEC(0.00f, 0.82f, 0.18f, 0.91f, 0.45f, 0.88f, 0.85f, 0.64f, 1.44f), SEC(0.95f, 0.82f, 0.18f, 0.91f, 0.45f, 0.88f, 0.86f, 0.63f, 1.42f),
               SEC(1.50f, 0.82f, 0.18f, 0.91f, 0.45f, 0.88f, 0.90f, 0.72f, 0.94f), SEC(2.14f, 0.80f, 0.20f, 0.90f, 0.46f, 0.86f, 0.90f, 0.70f, 0.92f),
               SEC(2.25f, 0.62f, 0.26f, 0.80f, 0.44f, 0.74f, 0.88f, 0.58f, 0.90f) },
      .s_cowl = 3, .s_roof_f = 4, .s_roof_r = 5, .s_boot = 6, .bonnet0 = 1, .bonnet1 = 3, .boot0 = 6, .boot1 = 7, .door0 = 3, .door1 = 5,
      .wheel_r = 0.31f, .wheel_w = 0.21f, .nax = 2, .axz = { -1.38f, 1.36f }, .axx = { 0.83f, 0.83f }, .wseg = 8,
      .hl = { 0.64f, 0.56f, -2.18f }, .tl = { 0.66f, 0.70f, 2.24f }, .lamp_w = 0.28f, .lamp_h = 0.18f, .wing = 4, .num = 0, .nvar = 2,
      .var = { P(1E8C8C, F2EED6, 0E4545, 0, 2), P(E8D9A0, 1E8C8C, 0E4545, 0, 2), P(D65A2A, F2EED6, 3A1A0E, 0, 3) },
      .rim_style = 0, .exh_x = 0.44f, .lod1_sec = { 1, 3, 4, 5, 7, -1 }, .glass_dark = 1, .crisp = 0, .mirrors = 1,
      .tl_style = 0, .hl_style = 0, .crown = 0.025f, .exh_r = 0.040f, .grille = 1, .tail_dark = 0.14f },
};

int art_traffic_count(void) { return (int)(sizeof TRAF / sizeof TRAF[0]); }
const VDef *art_traffic_def(int i) { return &TRAF[i < 0 || i >= art_traffic_count() ? 0 : i]; }
