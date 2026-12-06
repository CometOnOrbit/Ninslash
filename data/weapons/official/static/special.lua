-- Official weapon data. Loaded in manifest order and compiled into immutable profiles.

weapon.define {
  id = "official:static:cluster",
  schema = 4,
  behavior = {"cluster", "explosion_smoke"},
  kind = weapon.kind.static,
  static_type = weapon.static.cluster,
  max_level = 2,

  combat_template = weapon.combat.projectile,
  visual_template = weapon.visual.weapon,

  combat = {
    fire_rate = 600,
    full_auto = true,
    max_ammo = weapon.curve.integer_linear(15, 15, 2),
    uses_ammo = true,
    projectile_spread = 0.04,
    projectile_speed = weapon.curve.integer_linear(1000, 0, 2),
    projectile_curvature = weapon.curve.integer_linear(7, 0, 2),
    projectile_life = weapon.curve.linear(2, 0, 2),
    explosion_size = 140,
    explosion_damage = 34,
    burst_count = weapon.curve.integer_linear(1, 3, 2),
    burst_reload = weapon.curve.linear(0.9, -0.6, 2),
    ai_attack_range = 700,
    valid_for_turret = true,
    explosive_projectile = true,
    cursor_weapon = weapon.curve.cycle {1, 7, 3, 9, 5},
    cost = weapon.curve.cost(10, 20, 2),
    projectile_bounces = weapon.curve.integer_linear(0, 0, 2),
    auto_pick = true,
  },
  visuals = {
    visual_size = {6, 3},
    render_offset_x = 24,
    muzzle_offset = {64, -4},
    projectile_offset = {66, -12},
    hand_offset = {-16, 4},
    color_swap_x = weapon.curve.linear(0, 0.7, 2),
    color_swap_y = weapon.curve.linear(0, 0.5, 2),
    render_recoil = 17.25,
    projectile_size = weapon.curve.linear(1, 0, 2),
    projectile_sprite = 14,
    explosion_sprite = 279,
    explosion_sound = 11,
    fire_sound = 4,
    screenshake_amount = 0.136,
  },
}

weapon.define {
  id = "official:static:shuriken",
  schema = 4,
  behavior = {"shuriken"},
  kind = weapon.kind.static,
  static_type = weapon.static.shuriken,
  max_level = 0,

  combat_template = weapon.combat.throw,
  visual_template = weapon.visual.item,

  combat = {
    full_auto = true,
    projectile_damage = 100,
    melee_hit_radius = 20,
    ai_attack_range = 700,
    throw_force = 1.4,
    cursor_weapon = weapon.curve.cycle {7, 3, 9, 5, 1},
    cost = weapon.curve.integer_linear(10, 1350, 15),
    auto_pick = true,
  },
  visuals = {
    visual_size = {4, 4},
    render_offset_x = 10,
    projectile_size = 2.5,
    projectile_trace_type = -4,
    trace_threshold = 20,
  },
}

weapon.define {
  id = "official:static:claw",
  schema = 4,
  behavior = {"claw"},
  kind = weapon.kind.static,
  static_type = weapon.static.claw,
  max_level = 0,

  combat_template = weapon.combat.melee,
  visual_template = weapon.visual.melee_small,

  combat = {
    fire_rate = 350,
    full_auto = true,
    projectile_damage = 20,
    melee_hit_radius = 40,
    ai_attack_range = 80,
    cursor_weapon = weapon.curve.cycle {3, 9, 5, 1, 7},
    cost = weapon.curve.integer_linear(10, 1350, 15),
  },
  visuals = {
    visual_size = {4, 2},
    render_offset = {-20, -4},
    projectile_offset = {36, -4},
  },
}

weapon.define {
  id = "official:static:bomb",
  schema = 4,
  behavior = {"bomb"},
  kind = weapon.kind.static,
  static_type = weapon.static.bomb,
  max_level = 0,

  combat_template = weapon.combat.activate,
  visual_template = weapon.visual.item,

  combat = {
    fire_rate = 350,
    full_auto = true,
    explosion_size = 400,
    explosion_damage = 240,
    throw_force = 0.4,
    explosive_projectile = true,
    cursor_weapon = weapon.curve.cycle {9, 5, 1, 7, 3},
    cost = weapon.curve.integer_linear(10, 1350, 15),
    auto_pick = true,
  },
  visuals = {
    visual_size = {3, 4},
    render_offset_x = 8,
    explosion_sprite = 279,
    explosion_sound = 11,
    screenshake_amount = 0.96,
  },
}

weapon.define {
  id = "official:static:ball",
  schema = 4,
  behavior = {"ball"},
  kind = weapon.kind.static,
  static_type = weapon.static.ball,
  max_level = 0,

  combat_template = weapon.combat.throw,
  visual_template = weapon.visual.item,

  combat = {
    full_auto = true,
    throw_force = 1.4,
    cursor_weapon = weapon.curve.cycle {5, 1, 7, 3, 9},
    cost = weapon.curve.integer_linear(10, 1350, 15),
    auto_pick = true,
  },
  visuals = {
    visual_size = {4, 4},
    render_offset_x = 16,
    projectile_size = 2,
    projectile_trace_type = 8,
  },
}

-- Hold to whirl, release to throw the ball out: reach and power grow with the charge, and only the
-- ball hits (src/game/flail.h). Dropped by flail brutes; not in the random weapon pool.
weapon.define {
  id = "official:static:flail",
  schema = 4,
  behavior = {"melee", "hammer_impact", "flail"},
  kind = weapon.kind.static,
  static_type = weapon.static.flail,
  max_level = 0,

  combat_template = weapon.combat.charge,
  visual_template = weapon.visual.item,

  combat = {
    fire_rate = 650,
    full_auto = true,
    projectile_damage = 34,
    projectile_knockback = 7,
    melee_hit_radius = 56,
    ai_attack_range = 260,
    cursor_weapon = weapon.curve.cycle {1, 7, 3, 9, 5},
    cost = weapon.curve.integer_linear(10, 1350, 15),
    auto_pick = true,
    charge_power_min = 0.6,
    charge_power_max = 2.2,
  },
  visuals = {
    visual_size = {4, 4},
    render_offset_x = 8,
    static_sprite = 636,
  },
}

-- Hold to open the blades, release to snip shut in front of you; a kill with it cuts off one of the
-- victim's parts (src/game/scissors.h). Dropped by snippers; not in the random weapon pool.
weapon.define {
  id = "official:static:scissors",
  schema = 4,
  behavior = {"melee", "scissors"},
  kind = weapon.kind.static,
  static_type = weapon.static.scissors,
  max_level = 0,

  combat_template = weapon.combat.charge,
  visual_template = weapon.visual.item,

  combat = {
    fire_rate = 420,
    full_auto = true,
    projectile_damage = 30,
    projectile_knockback = 4,
    melee_hit_radius = 46,
    ai_attack_range = 160,
    cursor_weapon = weapon.curve.cycle {3, 9, 5, 1, 7},
    cost = weapon.curve.integer_linear(10, 1350, 15),
    auto_pick = true,
    charge_power_min = 0.5,
    charge_power_max = 2.6,
  },
  visuals = {
    visual_size = {4, 4},
    render_offset_x = 8,
    projectile_offset = {44, 0},
    fire_sound = 3,
    static_sprite = 641,
  },
}

-- Classic Teeworlds weapons dropped by Teeworlds Tee enemies in Invasion mode.
weapon.define {
  id = "official:static:tee_hammer",
  schema = 4,
  behavior = {"melee", "hammer_impact"},
  kind = weapon.kind.static,
  static_type = weapon.static.tee_hammer,
  max_level = 0,

  combat_template = weapon.combat.melee,
  visual_template = weapon.visual.melee_small,

  combat = {
    fire_rate = 300,
    full_auto = true,
    projectile_damage = 38,
    projectile_knockback = 12,
    melee_hit_radius = 48,
    ai_attack_range = 80,
    cursor_weapon = weapon.curve.cycle {1, 7, 3, 9, 5},
    cost = 10,
    auto_pick = true,
  },
  visuals = {
    visual_size = {4, 3},
    render_offset = {6, -4},
    projectile_offset = {32, -4},
    fire_sound = 5,
  },
}

weapon.define {
  id = "official:static:tee_gun",
  schema = 4,
  behavior = {"compact_gun_hands", "impact_spark"},
  kind = weapon.kind.static,
  static_type = weapon.static.tee_gun,
  max_level = 0,

  combat_template = weapon.combat.projectile,
  visual_template = weapon.visual.compact_weapon,

  combat = {
    fire_rate = 180,
    full_auto = true,
    max_ammo = 0,
    uses_ammo = false,
    projectile_spread = 0.03,
    projectile_speed = 1400,
    projectile_curvature = 1.25,
    projectile_life = 1.6,
    projectile_damage = 22,
    projectile_knockback = 3,
    ai_attack_range = 650,
    cursor_weapon = weapon.curve.cycle {5, 1, 7, 3, 9},
    cost = 10,
    auto_pick = true,
  },
  visuals = {
    visual_size = {4, 2},
    render_offset = {16, -6},
    muzzle_offset = {22, -5},
    projectile_offset = {34, -12},
    render_recoil = 12,
    projectile_size = 0.85,
    projectile_trace_type = 4,
    fire_sound = 0,
  },
}

weapon.define {
  id = "official:static:tee_shotgun",
  schema = 4,
  behavior = {"impact_spark"},
  kind = weapon.kind.static,
  static_type = weapon.static.tee_shotgun,
  max_level = 0,

  combat_template = weapon.combat.projectile,
  visual_template = weapon.visual.compact_weapon,

  combat = {
    fire_rate = 520,
    full_auto = true,
    max_ammo = 20,
    uses_ammo = true,
    shot_spread = 5,
    projectile_spread = 0.09,
    projectile_speed = 1450,
    projectile_curvature = 1.25,
    projectile_life = 0.4,
    projectile_damage = 16,
    projectile_knockback = 5,
    weapon_knockback = 4,
    ai_attack_range = 420,
    cursor_weapon = weapon.curve.cycle {3, 9, 5, 1, 7},
    cost = 15,
    auto_pick = true,
  },
  visuals = {
    visual_size = {8, 2},
    render_offset = {14, -6},
    muzzle_offset = {32, -5},
    projectile_offset = {42, -12},
    render_recoil = 16,
    projectile_size = 0.75,
    projectile_trace_type = 4,
    fire_sound = 1,
  },
}

weapon.define {
  id = "official:static:tee_grenade",
  schema = 4,
  behavior = {"explosion_smoke"},
  kind = weapon.kind.static,
  static_type = weapon.static.tee_grenade,
  max_level = 0,

  combat_template = weapon.combat.projectile,
  visual_template = weapon.visual.compact_weapon,

  combat = {
    fire_rate = 540,
    full_auto = true,
    max_ammo = 15,
    uses_ammo = true,
    projectile_speed = 1050,
    projectile_curvature = 7.0,
    projectile_life = 2.0,
    projectile_damage = 24,
    explosive_projectile = true,
    explosion_size = 180,
    explosion_damage = 68,
    projectile_knockback = 9,
    weapon_knockback = 5,
    ai_attack_range = 600,
    cursor_weapon = weapon.curve.cycle {7, 3, 9, 5, 1},
    cost = 18,
    auto_pick = true,
  },
  visuals = {
    visual_size = {7, 2},
    render_offset = {14, -6},
    muzzle_offset = {30, -5},
    projectile_offset = {40, -12},
    render_recoil = 16,
    projectile_size = 1.6,
    projectile_sprite = 13,
    projectile_trace_type = 7,
    fire_sound = 4,
    explosion_sound = 11,
  },
}

weapon.define {
  id = "official:static:tee_rifle",
  schema = 4,
  behavior = {},
  kind = weapon.kind.static,
  static_type = weapon.static.tee_rifle,
  max_level = 0,

  combat_template = weapon.combat.projectile,
  visual_template = weapon.visual.compact_weapon,

  combat = {
    fire_rate = 760,
    full_auto = true,
    max_ammo = 15,
    uses_ammo = true,
    projectile_life = 0.5,
    laser_weapon = true,
    aimline = true,
    laser_range = 800,
    projectile_damage = 75,
    projectile_knockback = 6,
    ai_attack_range = 750,
    cursor_weapon = weapon.curve.cycle {9, 5, 1, 7, 3},
    cost = 20,
    auto_pick = true,
  },
  visuals = {
    visual_size = {7, 3},
    render_offset = {14, -6},
    muzzle_offset = {30, -5},
    projectile_offset = {40, -12},
    render_recoil = 14,
    fire_sound = 12,
  },
}

weapon.define {
  id = "official:static:tee_ninja",
  schema = 4,
  behavior = {"melee", "hammer_impact"},
  kind = weapon.kind.static,
  static_type = weapon.static.tee_ninja,
  max_level = 0,

  combat_template = weapon.combat.melee,
  visual_template = weapon.visual.melee_small,

  combat = {
    fire_rate = 400,
    full_auto = true,
    projectile_damage = 64,
    projectile_knockback = 10,
    melee_hit_radius = 62,
    weapon_knockback = -18,
    ai_attack_range = 160,
    cursor_weapon = weapon.curve.cycle {5, 1, 7, 3, 9},
    cost = 22,
    auto_pick = true,
  },
  visuals = {
    visual_size = {8, 2},
    render_offset = {12, -4},
    projectile_offset = {40, -4},
    fire_sound = 7,
  },
}

-- Five special carrier-dropped static weapons (design/weapons5/HANDOFF.md).
weapon.define {
  id = "official:static:boomerang",
  schema = 4,
  behavior = {"melee", "boomerang"},
  kind = weapon.kind.static,
  static_type = weapon.static.boomerang,
  max_level = 0,

  combat_template = weapon.combat.charge,
  visual_template = weapon.visual.item,

  combat = {
    fire_rate = 300,
    full_auto = true,
    projectile_damage = 26,
    projectile_knockback = 6,
    ai_attack_range = 420,
    cursor_weapon = weapon.curve.cycle {5, 1, 7, 3, 9},
    cost = weapon.curve.integer_linear(10, 1350, 15),
    auto_pick = true,
    charge_power_min = 0.6,
    charge_power_max = 2.0,
  },
  visuals = {
    visual_size = {3, 3},
    static_sprite = 664,
  },
}

weapon.define {
  id = "official:static:harpoon",
  schema = 4,
  behavior = {"harpoon", "impact_spark"},
  kind = weapon.kind.static,
  static_type = weapon.static.harpoon,
  max_level = 0,

  combat_template = weapon.combat.projectile,
  visual_template = weapon.visual.weapon,

  combat = {
    fire_rate = 900,
    full_auto = false,
    max_ammo = 8,
    uses_ammo = true,
    projectile_speed = 1800,
    projectile_life = 2.0,
    projectile_damage = 18,
    projectile_knockback = 0,
    ai_attack_range = 650,
    cursor_weapon = weapon.curve.cycle {7, 3, 9, 5, 1},
    cost = weapon.curve.integer_linear(10, 1350, 15),
    auto_pick = true,
  },
  visuals = {
    visual_size = {5, 2},
    render_offset = {34, -4},
    muzzle_offset = {31, -4},
    hand_offset = {-30, 3},
    render_recoil = 12,
    static_sprite = 678,
  },
}

weapon.define {
  id = "official:static:cryo",
  schema = 4,
  behavior = {"cryo"},
  kind = weapon.kind.static,
  static_type = weapon.static.cryo,
  max_level = 0,

  combat_template = weapon.combat.hold,
  visual_template = weapon.visual.weapon,

  combat = {
    fire_rate = 40,
    full_auto = true,
    max_ammo = 100,
    uses_ammo = true,
    projectile_damage = 1,
    ai_attack_range = 240,
    cursor_weapon = weapon.curve.cycle {9, 5, 1, 7, 3},
    cost = weapon.curve.integer_linear(10, 1350, 15),
    auto_pick = true,
  },
  visuals = {
    visual_size = {6, 3},
    render_offset = {32, -8},
    muzzle_offset = {37, 1},
    hand_offset = {-27, 11},
    static_sprite = 682,
  },
}

weapon.define {
  id = "official:static:spiked_bat",
  schema = 4,
  behavior = {"melee", "hammer_impact", "parry"},
  kind = weapon.kind.static,
  static_type = weapon.static.spiked_bat,
  max_level = 0,

  combat_template = weapon.combat.melee,
  visual_template = weapon.visual.item,

  combat = {
    fire_rate = 450,
    full_auto = true,
    projectile_damage = 32,
    projectile_knockback = 9,
    melee_hit_radius = 46,
    ai_attack_range = 100,
    cursor_weapon = weapon.curve.cycle {1, 7, 3, 9, 5},
    cost = weapon.curve.integer_linear(10, 1350, 15),
    auto_pick = true,
  },
  visuals = {
    visual_size = {5, 1},
    fire_sound = 5,
    static_sprite = 681,
  },
}

weapon.define {
  id = "official:static:saw_launcher",
  schema = 4,
  behavior = {"sawblade", "impact_spark"},
  kind = weapon.kind.static,
  static_type = weapon.static.saw_launcher,
  max_level = 0,

  combat_template = weapon.combat.projectile,
  visual_template = weapon.visual.weapon,

  combat = {
    fire_rate = 700,
    full_auto = true,
    max_ammo = 6,
    uses_ammo = true,
    projectile_speed = 1000,
    projectile_life = 4.0,
    projectile_damage = 22,
    projectile_knockback = 3,
    ai_attack_range = 600,
    cursor_weapon = weapon.curve.cycle {3, 9, 5, 1, 7},
    cost = weapon.curve.integer_linear(10, 1350, 15),
    auto_pick = true,
  },
  visuals = {
    visual_size = {6, 3},
    render_offset = {30, -8},
    muzzle_offset = {34, -1},
    hand_offset = {-24, 12},
    render_recoil = 16,
    static_sprite = 683,
  },
}
