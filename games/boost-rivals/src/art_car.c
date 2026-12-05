/* art_car.c - the eight original race cars (three classes).  All shapes are tables of cross sections; see art.h.
 *   compact:  0 Rook (hot hatch)   1 Pico (tall boxy hatch)   2 Wasp (low fastback coupe, big wing)
 *   sport:    3 Vesper (long-bonnet muscle coupe)   4 Argo (open roadster, roll hoop)   5 Talon (low wedge)
 *   super:    6 Halcyon (cab-forward wide supercar)   7 Nimbus (long-tail GT with fins)
 * Metres, z negative = forward, centre of the car at z = 0, y = 0 is the road.  Section rows are
 *   z, sill (half width, height), flank, belt, roof edge (the deck edge outside the cabin).
 * Sections 0 and 1 make the front bumper strip, the last two the rear bumper strip; the last section is the flat tail
 * (it must be tall: the tail lamps, plate and valance are painted on it).  None of these shapes, names or liveries is
 * taken from a real car.
 */
#include "art.h"

#define SEC(z, ws, ys, wf, yf, wb, yb, wr, yr) { z, ws, ys, wf, yf, wb, yb, wr, yr, 0 }
#define P(b, s, a, r, m) { 0x##b, 0x##s, 0x##a, 0x##r, m }

static const VDef CARS[] = {
    { /* 0 Rook: hot hatch with a roof spoiler */
      .name = "Rook", .cls = 0, .style = ASTYLE_CAR, .lay = &ART_LAY_CAR, .nsec = 11,
      .sec = { SEC(-1.99f, 0.46f, 0.30f, 0.56f, 0.40f, 0.52f, 0.52f, 0.40f, 0.56f), SEC(-1.86f, 0.68f, 0.23f, 0.80f, 0.39f, 0.76f, 0.62f, 0.54f, 0.69f),
               SEC(-1.45f, 0.77f, 0.20f, 0.87f, 0.41f, 0.84f, 0.70f, 0.63f, 0.76f), SEC(-0.80f, 0.80f, 0.20f, 0.89f, 0.43f, 0.86f, 0.76f, 0.66f, 0.81f),
               SEC(-0.40f, 0.80f, 0.20f, 0.89f, 0.44f, 0.86f, 0.80f, 0.68f, 0.86f), SEC(0.15f, 0.80f, 0.20f, 0.89f, 0.45f, 0.86f, 0.85f, 0.60f, 1.36f),
               SEC(0.95f, 0.80f, 0.20f, 0.89f, 0.45f, 0.86f, 0.86f, 0.58f, 1.37f), SEC(1.66f, 0.79f, 0.21f, 0.88f, 0.46f, 0.85f, 0.90f, 0.64f, 0.97f),
               SEC(1.85f, 0.77f, 0.22f, 0.86f, 0.46f, 0.83f, 0.89f, 0.62f, 0.94f), SEC(1.95f, 0.72f, 0.24f, 0.85f, 0.44f, 0.82f, 0.86f, 0.60f, 0.91f),
               SEC(1.99f, 0.60f, 0.24f, 0.78f, 0.44f, 0.76f, 0.85f, 0.54f, 0.90f) },
      .s_cowl = 4, .s_roof_f = 5, .s_roof_r = 6, .s_boot = 7, .bonnet0 = 1, .bonnet1 = 4, .boot0 = 7, .boot1 = 9, .door0 = 4, .door1 = 6,
      .wheel_r = 0.31f, .wheel_w = 0.23f, .nax = 2, .axz = { -1.22f, 1.22f }, .axx = { 0.84f, 0.84f }, .wseg = 10,
      .hl = { 0.57f, 0.50f, -1.98f }, .tl = { 0.60f, 0.68f, 1.99f }, .lamp_w = 0.40f, .lamp_h = 0.26f, .wing = 1, .wing_sec = 6, .num = 7, .nvar = 4,
      .var = { P(D9402A, F2EFE4, 1F2430, 0, 1), P(2E6FD0, F4C21E, 14213D, 0, 2), P(F1EEE3, C62B34, 22262E, 22262E, 3), P(3C9A4F, F2F0E8, 153020, 0, 4) },
      .rim_style = 0, .exh_x = 0.38f, .lod1_sec = { 1, 4, 5, 6, 7, 9, -1 }, .glass_dark = 0, .cab_pillar = 0.0f, .crisp = 0, .mirrors = 1,
      .tl_style = 0, .hl_style = 0, .crown = 0.035f, .plate_y = 0.0f, .exh_style = 0, .exh_r = 0.045f, .grille = 0, .tail_dark = 0.18f, .hmsl = 1 },
    { /* 1 Pico: tall boxy hatch, near-vertical tailgate, tall slim tail lamps */
      .name = "Pico", .cls = 0, .style = ASTYLE_CAR, .lay = &ART_LAY_CAR, .nsec = 11,
      .sec = { SEC(-1.775f, 0.46f, 0.30f, 0.54f, 0.42f, 0.50f, 0.56f, 0.40f, 0.60f), SEC(-1.65f, 0.66f, 0.23f, 0.78f, 0.42f, 0.74f, 0.70f, 0.55f, 0.78f),
               SEC(-1.30f, 0.75f, 0.20f, 0.84f, 0.43f, 0.81f, 0.76f, 0.63f, 0.83f), SEC(-0.75f, 0.77f, 0.20f, 0.85f, 0.45f, 0.83f, 0.82f, 0.66f, 0.88f),
               SEC(-0.45f, 0.77f, 0.20f, 0.85f, 0.46f, 0.83f, 0.86f, 0.66f, 0.92f), SEC(0.05f, 0.77f, 0.20f, 0.85f, 0.47f, 0.83f, 0.90f, 0.62f, 1.52f),
               SEC(1.05f, 0.77f, 0.20f, 0.85f, 0.47f, 0.83f, 0.92f, 0.60f, 1.53f), SEC(1.52f, 0.76f, 0.21f, 0.84f, 0.48f, 0.82f, 0.94f, 0.62f, 1.02f),
               SEC(1.66f, 0.74f, 0.22f, 0.82f, 0.48f, 0.80f, 0.93f, 0.60f, 0.98f), SEC(1.74f, 0.70f, 0.24f, 0.81f, 0.46f, 0.78f, 0.90f, 0.58f, 0.95f),
               SEC(1.775f, 0.58f, 0.24f, 0.74f, 0.46f, 0.72f, 0.90f, 0.54f, 0.94f) },
      .s_cowl = 4, .s_roof_f = 5, .s_roof_r = 6, .s_boot = 7, .bonnet0 = 1, .bonnet1 = 4, .boot0 = 7, .boot1 = 9, .door0 = 4, .door1 = 6,
      .wheel_r = 0.28f, .wheel_w = 0.21f, .nax = 2, .axz = { -1.08f, 1.06f }, .axx = { 0.81f, 0.81f }, .wseg = 10,
      .hl = { 0.54f, 0.52f, -1.77f }, .tl = { 0.56f, 0.76f, 1.775f }, .lamp_w = 0.26f, .lamp_h = 0.36f, .wing = 0, .num = 4, .nvar = 4,
      .var = { P(F2C21B, 1E2230, 1E2230, 0, 8), P(C2307A, F4EFE6, 2A1B33, 0, 5), P(38B6C9, F0EFE6, 13344A, 0, 3), P(7A4BC4, F6C21F, 2A1B33, 0, 2) },
      .rim_style = 1, .exh_x = 0.34f, .lod1_sec = { 1, 4, 5, 6, 7, 9, -1 }, .glass_dark = 1, .cab_pillar = 0.0f, .crisp = 0, .mirrors = 1,
      .tl_style = 4, .hl_style = 1, .crown = 0.03f, .exh_style = 0, .exh_r = 0.040f, .grille = 1, .tail_dark = 0.15f, .hmsl = 1 },
    { /* 2 Wasp: low fastback coupe with a big wing */
      .name = "Wasp", .cls = 0, .style = ASTYLE_CAR, .lay = &ART_LAY_CAR, .nsec = 11,
      .sec = { SEC(-1.95f, 0.50f, 0.27f, 0.60f, 0.38f, 0.56f, 0.50f, 0.44f, 0.54f), SEC(-1.82f, 0.74f, 0.19f, 0.88f, 0.36f, 0.84f, 0.58f, 0.62f, 0.64f),
               SEC(-1.40f, 0.80f, 0.18f, 0.90f, 0.38f, 0.87f, 0.64f, 0.66f, 0.70f), SEC(-0.80f, 0.81f, 0.18f, 0.91f, 0.40f, 0.88f, 0.68f, 0.68f, 0.73f),
               SEC(-0.30f, 0.81f, 0.18f, 0.91f, 0.41f, 0.88f, 0.72f, 0.69f, 0.76f), SEC(0.40f, 0.81f, 0.18f, 0.91f, 0.43f, 0.88f, 0.76f, 0.56f, 1.28f),
               SEC(0.85f, 0.81f, 0.18f, 0.91f, 0.43f, 0.88f, 0.77f, 0.54f, 1.28f), SEC(1.70f, 0.80f, 0.19f, 0.90f, 0.44f, 0.87f, 0.80f, 0.62f, 0.84f),
               SEC(1.84f, 0.77f, 0.20f, 0.88f, 0.44f, 0.84f, 0.80f, 0.62f, 0.83f), SEC(1.91f, 0.72f, 0.22f, 0.86f, 0.43f, 0.82f, 0.78f, 0.60f, 0.81f),
               SEC(1.95f, 0.60f, 0.24f, 0.78f, 0.42f, 0.72f, 0.76f, 0.54f, 0.80f) },
      .s_cowl = 4, .s_roof_f = 5, .s_roof_r = 6, .s_boot = 7, .bonnet0 = 1, .bonnet1 = 4, .boot0 = 7, .boot1 = 9, .door0 = 4, .door1 = 6,
      .wheel_r = 0.32f, .wheel_w = 0.24f, .nax = 2, .axz = { -1.20f, 1.18f }, .axx = { 0.85f, 0.85f }, .wseg = 10,
      .hl = { 0.62f, 0.46f, -1.94f }, .tl = { 0.62f, 0.60f, 1.95f }, .lamp_w = 0.44f, .lamp_h = 0.20f, .wing = 2, .num = 3, .nvar = 4,
      .var = { P(1F1F27, E8442B, E8442B, 0, 8), P(E8E4D6, 1F5FC4, 1F5FC4, 0, 2), P(E7A21C, 1B1B22, 1B1B22, 0, 1), P(2A9D5F, F2EFE6, 123B26, 0, 6) },
      .rim_style = 2, .exh_x = 0.42f, .lod1_sec = { 1, 4, 5, 6, 7, 9, -1 }, .glass_dark = 0, .cab_pillar = 0.0f, .crisp = 0, .mirrors = 1,
      .tl_style = 2, .hl_style = 2, .crown = 0.03f, .exh_style = 1, .exh_r = 0.045f, .grille = 3, .tail_dark = 0.16f },
    { /* 3 Vesper: long-bonnet muscle coupe, triple round lamps, ducktail */
      .name = "Vesper", .cls = 1, .style = ASTYLE_CAR, .lay = &ART_LAY_CAR, .nsec = 11,
      .sec = { SEC(-2.22f, 0.54f, 0.26f, 0.66f, 0.36f, 0.62f, 0.48f, 0.46f, 0.52f), SEC(-2.08f, 0.80f, 0.17f, 0.92f, 0.34f, 0.88f, 0.56f, 0.66f, 0.62f),
               SEC(-1.55f, 0.84f, 0.16f, 0.94f, 0.36f, 0.90f, 0.63f, 0.70f, 0.68f), SEC(-0.80f, 0.84f, 0.16f, 0.94f, 0.38f, 0.91f, 0.68f, 0.70f, 0.73f),
               SEC(-0.25f, 0.84f, 0.16f, 0.94f, 0.39f, 0.91f, 0.70f, 0.70f, 0.74f), SEC(0.55f, 0.84f, 0.16f, 0.94f, 0.40f, 0.91f, 0.72f, 0.58f, 1.14f),
               SEC(1.00f, 0.84f, 0.16f, 0.94f, 0.40f, 0.91f, 0.73f, 0.56f, 1.13f), SEC(1.78f, 0.83f, 0.17f, 0.93f, 0.41f, 0.89f, 0.76f, 0.66f, 0.80f),
               SEC(2.02f, 0.80f, 0.18f, 0.91f, 0.41f, 0.86f, 0.77f, 0.66f, 0.78f), SEC(2.13f, 0.74f, 0.20f, 0.88f, 0.40f, 0.83f, 0.77f, 0.62f, 0.77f),
               SEC(2.22f, 0.60f, 0.24f, 0.78f, 0.40f, 0.74f, 0.75f, 0.54f, 0.76f) },
      .s_cowl = 4, .s_roof_f = 5, .s_roof_r = 6, .s_boot = 7, .bonnet0 = 1, .bonnet1 = 4, .boot0 = 7, .boot1 = 9, .door0 = 4, .door1 = 6,
      .wheel_r = 0.335f, .wheel_w = 0.27f, .nax = 2, .axz = { -1.42f, 1.38f }, .axx = { 0.88f, 0.88f }, .wseg = 10,
      .hl = { 0.64f, 0.44f, -2.21f }, .tl = { 0.56f, 0.56f, 2.22f }, .lamp_w = 0.46f, .lamp_h = 0.22f, .wing = 6, .num = 8, .nvar = 4,
      .var = { P(B3202A, E9E6DC, 1A1A20, 0, 8), P(2B3F7A, C9CED8, 111B3A, 0, 1), P(C8CBD2, 16161C, 16161C, 0, 2), P(16161C, E0A12A, E0A12A, 0, 6) },
      .rim_style = 3, .exh_x = 0.50f, .lod1_sec = { 1, 4, 5, 6, 7, 9, -1 }, .glass_dark = 0, .cab_pillar = 0.0f, .crisp = 0, .mirrors = 1,
      .tl_style = 5, .hl_style = 3, .crown = 0.03f, .exh_style = 2, .exh_r = 0.042f, .grille = 2, .tail_dark = 0.20f },
    { /* 4 Argo: open roadster with a roll hoop and a low windscreen */
      .name = "Argo", .cls = 1, .style = ASTYLE_CAR, .lay = &ART_LAY_CAR, .nsec = 12,
      .sec = { SEC(-2.00f, 0.50f, 0.26f, 0.60f, 0.36f, 0.56f, 0.48f, 0.44f, 0.52f), SEC(-1.86f, 0.74f, 0.19f, 0.86f, 0.36f, 0.82f, 0.58f, 0.62f, 0.64f),
               SEC(-1.35f, 0.78f, 0.18f, 0.88f, 0.38f, 0.85f, 0.64f, 0.66f, 0.70f), SEC(-0.70f, 0.79f, 0.18f, 0.89f, 0.40f, 0.86f, 0.68f, 0.68f, 0.73f),
               SEC(-0.30f, 0.79f, 0.18f, 0.89f, 0.41f, 0.86f, 0.70f, 0.66f, 0.75f), SEC(0.02f, 0.79f, 0.18f, 0.89f, 0.42f, 0.85f, 0.72f, 0.60f, 0.98f),
               SEC(0.08f, 0.79f, 0.18f, 0.89f, 0.42f, 0.85f, 0.72f, 0.64f, 0.72f), SEC(1.00f, 0.79f, 0.18f, 0.89f, 0.43f, 0.85f, 0.74f, 0.62f, 0.76f),
               SEC(1.35f, 0.79f, 0.18f, 0.89f, 0.43f, 0.85f, 0.77f, 0.66f, 0.82f), SEC(1.86f, 0.76f, 0.20f, 0.87f, 0.42f, 0.83f, 0.78f, 0.64f, 0.84f),
               SEC(1.94f, 0.70f, 0.22f, 0.85f, 0.41f, 0.80f, 0.77f, 0.62f, 0.82f), SEC(2.00f, 0.58f, 0.24f, 0.76f, 0.40f, 0.72f, 0.74f, 0.54f, 0.78f) },
      .s_cowl = 4, .s_roof_f = 5, .s_roof_r = 7, .s_boot = 8, .bonnet0 = 1, .bonnet1 = 4, .boot0 = 8, .boot1 = 10, .door0 = 4, .door1 = 7,
      .wheel_r = 0.32f, .wheel_w = 0.24f, .nax = 2, .axz = { -1.25f, 1.22f }, .axx = { 0.84f, 0.84f }, .wseg = 10,
      .hl = { 0.60f, 0.46f, -1.99f }, .tl = { 0.58f, 0.62f, 2.0f }, .lamp_w = 0.30f, .lamp_h = 0.24f, .wing = 0, .num = 5, .nvar = 4,
      .var = { P(2C5E3C, D9C27A, 1A2A20, 0, 2), P(E1E1DC, 2A3A66, 2A3A66, 0, 1), P(7B1E32, E9E4D5, 2A0F18, 0, 5), P(3C4A58, E9622A, E9622A, 0, 6) },
      .rim_style = 4, .exh_x = 0.40f, .lod1_sec = { 1, 4, 5, 6, 8, 10, -1 }, .glass_dark = 1, .cab_pillar = 0.0f, .crisp = 0, .mirrors = 1,
      .tl_style = 1, .hl_style = 1, .crown = 0.03f, .exh_style = 0, .exh_r = 0.046f, .grille = 0, .rear_glass = 1, .tail_dark = 0.14f, .hoops = 1 },
    { /* 5 Talon: low wedge with a big wing and a full-width light strip */
      .name = "Talon", .cls = 1, .style = ASTYLE_CAR, .lay = &ART_LAY_CAR, .nsec = 11,
      .sec = { SEC(-2.15f, 0.50f, 0.22f, 0.62f, 0.30f, 0.56f, 0.40f, 0.40f, 0.44f), SEC(-2.00f, 0.80f, 0.16f, 0.94f, 0.32f, 0.88f, 0.52f, 0.62f, 0.58f),
               SEC(-1.50f, 0.86f, 0.15f, 0.96f, 0.36f, 0.92f, 0.60f, 0.68f, 0.66f), SEC(-0.80f, 0.86f, 0.15f, 0.96f, 0.38f, 0.92f, 0.66f, 0.70f, 0.72f),
               SEC(-0.20f, 0.86f, 0.15f, 0.96f, 0.40f, 0.92f, 0.70f, 0.70f, 0.78f), SEC(0.45f, 0.86f, 0.15f, 0.96f, 0.41f, 0.92f, 0.74f, 0.58f, 1.12f),
               SEC(1.05f, 0.86f, 0.15f, 0.96f, 0.42f, 0.92f, 0.78f, 0.56f, 1.11f), SEC(1.78f, 0.88f, 0.16f, 0.98f, 0.44f, 0.94f, 0.86f, 0.70f, 0.92f),
               SEC(2.00f, 0.86f, 0.17f, 0.97f, 0.44f, 0.92f, 0.86f, 0.70f, 0.90f), SEC(2.10f, 0.78f, 0.19f, 0.94f, 0.43f, 0.88f, 0.84f, 0.66f, 0.88f),
               SEC(2.15f, 0.62f, 0.24f, 0.80f, 0.42f, 0.74f, 0.82f, 0.56f, 0.86f) },
      .s_cowl = 4, .s_roof_f = 5, .s_roof_r = 6, .s_boot = 7, .bonnet0 = 1, .bonnet1 = 4, .boot0 = 7, .boot1 = 9, .door0 = 4, .door1 = 6,
      .wheel_r = 0.335f, .wheel_w = 0.29f, .nax = 2, .axz = { -1.35f, 1.34f }, .axx = { 0.90f, 0.92f }, .wseg = 10,
      .hl = { 0.66f, 0.40f, -2.14f }, .tl = { 0.66f, 0.66f, 2.15f }, .lamp_w = 0.46f, .lamp_h = 0.17f, .wing = 2, .num = 1, .nvar = 4,
      .var = { P(F26A1B, 16161C, 16161C, 0, 8), P(6A2BA8, EFE3FF, 2A1250, 0, 2), P(16A3C4, F5F5F0, 0B3A48, 0, 1), P(E5DD3A, 1A1A20, 1A1A20, 0, 7) },
      .rim_style = 0, .roof_scoop = -1.0f, .exh_x = 0.50f, .lod1_sec = { 1, 4, 5, 6, 7, 9, -1 }, .glass_dark = 0, .cab_pillar = 0.0f, .crisp = 0, .mirrors = 1,
      .tl_style = 2, .hl_style = 2, .crown = 0.025f, .exh_style = 1, .exh_r = 0.048f, .grille = 2, .tail_dark = 0.20f },
    { /* 6 Halcyon: wide cab-forward supercar, engine deck, big diffuser, wrap lamps */
      .name = "Halcyon", .cls = 2, .style = ASTYLE_CAR, .lay = &ART_LAY_CAR, .nsec = 11,
      .sec = { SEC(-2.20f, 0.60f, 0.20f, 0.76f, 0.28f, 0.70f, 0.38f, 0.50f, 0.42f), SEC(-2.06f, 0.88f, 0.13f, 1.00f, 0.28f, 0.95f, 0.46f, 0.70f, 0.52f),
               SEC(-1.55f, 0.92f, 0.12f, 1.03f, 0.31f, 0.99f, 0.54f, 0.76f, 0.60f), SEC(-0.90f, 0.92f, 0.12f, 1.03f, 0.34f, 0.99f, 0.60f, 0.78f, 0.66f),
               SEC(-0.50f, 0.92f, 0.12f, 1.03f, 0.36f, 0.99f, 0.64f, 0.78f, 0.70f), SEC(0.10f, 0.92f, 0.12f, 1.03f, 0.38f, 0.99f, 0.68f, 0.58f, 1.08f),
               SEC(0.60f, 0.92f, 0.12f, 1.04f, 0.40f, 1.00f, 0.72f, 0.52f, 1.06f), SEC(1.00f, 0.92f, 0.12f, 1.05f, 0.42f, 1.02f, 0.78f, 0.72f, 0.88f),
               SEC(1.60f, 0.92f, 0.12f, 1.06f, 0.43f, 1.02f, 0.80f, 0.74f, 0.84f), SEC(2.08f, 0.88f, 0.14f, 1.02f, 0.42f, 0.96f, 0.76f, 0.72f, 0.80f),
               SEC(2.20f, 0.66f, 0.22f, 0.84f, 0.38f, 0.76f, 0.72f, 0.60f, 0.78f) },
      .s_cowl = 4, .s_roof_f = 5, .s_roof_r = 6, .s_boot = 7, .bonnet0 = 1, .bonnet1 = 4, .boot0 = 7, .boot1 = 9, .door0 = 4, .door1 = 6,
      .wheel_r = 0.34f, .wheel_w = 0.31f, .nax = 2, .axz = { -1.35f, 1.30f }, .axx = { 0.96f, 0.97f }, .wseg = 10,
      .hl = { 0.72f, 0.38f, -2.19f }, .tl = { 0.70f, 0.54f, 2.19f }, .lamp_w = 0.46f, .lamp_h = 0.22f, .wing = 2, .num = 9, .nvar = 4,
      .var = { P(D7D9DE, D02A2A, 1A1A20, 0, 1), P(0F1015, E8B923, E8B923, 0, 2), P(0E8B84, F2F0E8, 0A3F3C, 0, 8), P(C4162A, F0EFE8, 1A1A20, 0, 6) },
      .rim_style = 3, .exh_x = 0.55f, .lod1_sec = { 1, 4, 5, 6, 8, 9, -1 }, .glass_dark = 0, .cab_pillar = 0.0f, .crisp = 0, .mirrors = 1,
      .tl_style = 3, .hl_style = 3, .crown = 0.025f, .exh_style = 2, .exh_r = 0.040f, .grille = 2, .tail_dark = 0.22f, .wing_sec = 9 },
    { /* 7 Nimbus: long-tail GT with tail fins and round lamps */
      .name = "Nimbus", .cls = 2, .style = ASTYLE_CAR, .lay = &ART_LAY_CAR, .nsec = 11,
      .sec = { SEC(-2.35f, 0.58f, 0.22f, 0.72f, 0.30f, 0.66f, 0.40f, 0.48f, 0.44f), SEC(-2.20f, 0.86f, 0.13f, 0.99f, 0.28f, 0.94f, 0.48f, 0.70f, 0.54f),
               SEC(-1.55f, 0.92f, 0.12f, 1.02f, 0.32f, 0.98f, 0.58f, 0.76f, 0.64f), SEC(-0.90f, 0.92f, 0.12f, 1.02f, 0.36f, 0.98f, 0.64f, 0.78f, 0.70f),
               SEC(-0.45f, 0.92f, 0.12f, 1.02f, 0.38f, 0.98f, 0.68f, 0.78f, 0.72f), SEC(0.35f, 0.92f, 0.12f, 1.02f, 0.39f, 0.98f, 0.70f, 0.60f, 1.12f),
               SEC(0.95f, 0.92f, 0.12f, 1.02f, 0.40f, 0.98f, 0.74f, 0.58f, 1.10f), SEC(1.75f, 0.92f, 0.13f, 1.03f, 0.42f, 0.99f, 0.80f, 0.74f, 0.86f),
               SEC(2.10f, 0.92f, 0.14f, 1.03f, 0.43f, 0.97f, 0.82f, 0.74f, 0.86f), SEC(2.25f, 0.86f, 0.16f, 1.00f, 0.42f, 0.94f, 0.80f, 0.72f, 0.84f),
               SEC(2.35f, 0.66f, 0.24f, 0.80f, 0.40f, 0.74f, 0.76f, 0.56f, 0.80f) },
      .s_cowl = 4, .s_roof_f = 5, .s_roof_r = 6, .s_boot = 7, .bonnet0 = 1, .bonnet1 = 4, .boot0 = 7, .boot1 = 9, .door0 = 4, .door1 = 6,
      .wheel_r = 0.34f, .wheel_w = 0.30f, .nax = 2, .axz = { -1.50f, 1.42f }, .axx = { 0.96f, 0.97f }, .wseg = 10,
      .hl = { 0.72f, 0.42f, -2.34f }, .tl = { 0.66f, 0.58f, 2.35f }, .lamp_w = 0.34f, .lamp_h = 0.28f, .wing = 3, .num = 2, .nvar = 4,
      .var = { P(1B3E9C, F2F2EE, 14224F, 0, 1), P(E9E6DC, 8B1E2D, 1A1A20, 0, 2), P(2B2B33, 32D1B0, 32D1B0, 0, 5), P(F0A01B, 1B1B22, 1B1B22, 0, 3) },
      .rim_style = 1, .exh_x = 0.50f, .lod1_sec = { 1, 4, 5, 6, 7, 9, -1 }, .glass_dark = 1, .cab_pillar = 0.0f, .crisp = 0, .mirrors = 1,
      .tl_style = 1, .hl_style = 1, .crown = 0.03f, .exh_style = 0, .exh_r = 0.050f, .grille = 1, .tail_dark = 0.20f, .hmsl = 0 },
};

int art_car_count(void) { return (int)(sizeof CARS / sizeof CARS[0]); }
const VDef *art_car_def(int i) { return &CARS[i < 0 || i >= art_car_count() ? 0 : i]; }
