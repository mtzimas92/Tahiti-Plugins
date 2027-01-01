/* Made by tools/statnames.py: the text shown for each Must-have stat, in the order of xname(). */
static const char stat_labels[][28] = {
    "Signature: Team Attributes",   /* AllyPlusOneOnSignatureUse */
    "Brutal Damage Rating",         /* AmuletAffixBrutalDamage */
    "Critical Damage Rating",       /* AmuletAffixCritDamage */
    "Defense Rating",               /* AmuletAffixDefense */
    "Durability",                   /* AmuletAffixDurability */
    "Energy Projection",            /* AmuletAffixEnergy */
    "Energy Damage Rating",         /* AmuletAffixEnergyDamage */
    "Health",                       /* AmuletAffixHealth */
    "Intelligence",                 /* AmuletAffixIntelligence */
    "Mental Damage Rating",         /* AmuletAffixMentalDamage */
    "Physical Damage Rating",       /* AmuletAffixPhysicalDamage */
    "Speed",                        /* AmuletAffixSpeed */
    "Strength",                     /* AmuletAffixStrength */
    "Area Damage Rating",           /* AoeDamage */
    "Less Damage from Area",        /* AreaDefense */
    "Less Damage from Area",        /* AreaResist */
    "Attack Speed",                 /* AttackSpeed */
    "Attack Speed to Power Tab",    /* AttackSpeedTab */
    "Attributes",                   /* Attributes */
    "Deflect Rating",               /* Block */
    "Bonus Health",                 /* BonusHealth */
    "Bonus Spirit",                 /* BonusSpirit */
    "Damage Rating vs. Bosses",     /* BossDamage */
    "Brutal Damage Rating",         /* BrutalDamage */
    "Brutal Strike Rating",         /* BrutalStrike */
    "Brutal Strike: Summon Dmg",    /* BrutalStrikeSummonedAlly */
    "Chance to Create an Orb",      /* ChancetoCreateanOrb */
    "Away: Brutal Strike Chance",   /* Cosmic/AwayBrutalChance */
    "Away: Cooldown",               /* Cosmic/AwayCooldown */
    "Away: Critical Hit Chance",    /* Cosmic/AwayCritChance */
    "Invulnerable when Attacked",   /* Cosmic/InvulnProc */
    "Damage per Enemy Defeat",      /* Cosmic/KillBuff */
    "Med Kit Heals Team-Up",        /* Cosmic/MedkitRestore */
    "Med Kit: Team-Up Damage",      /* Cosmic/MedkitSteroid */
    "Spirit on Away Effect",        /* Cosmic/SpiritGain */
    "Team-Up Summon Duration",      /* Cosmic/SummonDuration */
    "Bosses Take More Damage",      /* Cosmic/VulnBuff */
    "Cosmic Affix",                 /* CosmicAffixes */
    "All Attributes",               /* CosmicAttributes */
    "In Combat: All Attributes",    /* CosmicAttributes2 */
    "In Combat: Spirit Cost",       /* CosmicCostReduction */
    "Defense Rating",               /* CosmicDefense */
    "In Combat: Defense Rating",    /* CosmicDefense2 */
    "Deflect Rating",               /* CosmicDeflect */
    "In Combat: Deflect Rating",    /* CosmicDeflect2 */
    "Dodge Rating",                 /* CosmicDodge */
    "In Combat: Dodge Rating",      /* CosmicDodge2 */
    "Spirit Cost",                  /* CosmicEndurance */
    "Health",                       /* CosmicHealth */
    "In Combat: Health",            /* CosmicHealth2 */
    "All Attributes",               /* CosmicMedallionPlusOneAll */
    "Med Kit Cooldown",             /* CosmicMedKit */
    "In Combat: Health Regen",      /* CosmicRegen */
    "Med Kit: Damage Shield",       /* CosmicShieldProc */
    "In Combat: Signature CD",      /* CosmicSignature */
    "Maximum Spirit",               /* CosmicSpirit */
    "In Combat: Maximum Spirit",    /* CosmicSpirit2 */
    "XP per Enemy Defeat",          /* CosmicXPPerKill */
    "Spirit Cost to Powers",        /* CostReduction */
    "Critical Hit Rating",          /* CritChance */
    "Critical Damage Rating",       /* CritDamage */
    "Critical Damage Rating",       /* CritDMG */
    "Critical Hit Rating",          /* CritRating */
    "Damage vs. Your Attackers",    /* DamageAggroed */
    "Energy Damage Rating",         /* DamageEnergy */
    "Energy + Physical Damage",     /* DamageEnergyPhysicalHybrid */
    "Hybrid Damage Rating",         /* DamageHybridAll */
    "Mental Damage Rating",         /* DamageMental */
    "Mental + Energy Damage",       /* DamageMentalEnergyHybrid */
    "Mental + Physical Damage",     /* DamageMentalPhysicalHybrid */
    "Physical Damage Rating",       /* DamagePhysical */
    "Damage Rating",                /* DamageRating */
    "Damage Shield",                /* DamageShieldProc */
    "Summon Damage Rating",         /* DamageSummoner */
    "Damage Rating vs. Bosses",     /* DamagevsBosses */
    "Defense Rating",               /* Defense */
    "Defense Rating",               /* DefenseAll */
    "Energy Defense",               /* DefenseEnergy */
    "Mental Defense",               /* DefenseMental */
    "Physical Defense",             /* DefensePhysical */
    "Dodge Rating",                 /* Dodge */
    "Condition Duration",           /* Duration */
    "Orb: Full Spirit Recovery",    /* EnduranceRegenProc */
    "Melee: Stop Enemy Regen",      /* EnemyRegenDebuff */
    "Maximum Spirit",               /* EnergyBonus */
    "XP Bonus",                     /* FindExp */
    "More Credits per Drop",        /* FindGold */
    "Rare Item Find",               /* FindRarity */
    "Special Item Find",            /* FindSpecials */
    "Melee: Frenzied (Strength)",   /* FrenzyStackingStrength */
    "Health on Basic Hit",          /* HealOnDefault */
    "Health on Hit",                /* HealOnHit */
    "Health on Enemy Defeat",       /* HealOnKill */
    "Health",                       /* Health */
    "Bonus when Health is Low",     /* HealthBelow */
    "Health",                       /* HealthMax */
    "Health on Hit",                /* HealthOnHit */
    "Health Regeneration",          /* HealthRegen */
    "Hero: Deflect Rating",         /* Hero/BlockRating */
    "Hero: Credits per Drop",       /* Hero/CreditFind */
    "Hero: Critical Damage",        /* Hero/CritDamage */
    "Hero: Defense",                /* Hero/Defense */
    "Hero: Dodge Rating",           /* Hero/DodgeRating */
    "Hero: Energy Damage",          /* Hero/EnergyDamage */
    "Hero: Health",                 /* Hero/Health */
    "Hero: Melee Damage",           /* Hero/MeleeDamage */
    "Hero: Mental Damage",          /* Hero/MentalDamage */
    "Hero: Physical Damage",        /* Hero/PhysicalDamage */
    "Hero: Ranged Damage",          /* Hero/RangedDamage */
    "Hero: Rare Item Find",         /* Hero/RareItemFind */
    "Hero: Special Item Find",      /* Hero/SpecialItemFind */
    "Med Kit Heals 20% More",       /* ImpMedKit/ImpMedKit */
    "Med Kit Heals 20% More",       /* ImprovedMedKit */
    "Moving: Dodge Rating",         /* Isotope/Dodge */
    "When Hit: Maximum Health",     /* Isotope/MaxHealth */
    "Med Kit: Extra Healing",       /* Isotope/MedKitHeal */
    "Kaecilius: Stun on Hit 1",     /* KaeciliusUniqueMedalPowerProcNEW */
    "Kaecilius: Stun on Hit 2",     /* KaeciliusUniqueMedalProc */
    "Kaecilius: Stun on Hit 3",     /* KaeciliusUniqueMedalProc2 */
    "Kaecilius: Stun on Hit 4",     /* KaeciliusUniqueMedalProc3 */
    "Med Kit Critical Heal",        /* MedallionMedkiCriticalHeal */
    "Heal Nearby Allies",           /* MedKitAllyHeal */
    "Med Kit: Team Spirit",         /* MedKitAllySpirit */
    "Med Kit Cooldown",             /* MedKitCD/MedKitCD */
    "Med Kit Cooldown",             /* MedKitCooldown */
    "Med Kit: Health and Spirit",   /* MedKitHealSpirit */
    "Med Kit: Invisibility",        /* MedKitInvisibility */
    "Med Kit: Move Speed",          /* MedKitMoveSpeed */
    "Melee Damage Rating",          /* MeleeDamage */
    "Damage after Power Use",       /* MovementPowerBoost */
    "Move Speed",                   /* MovementSpeed */
    "Move Speed",                   /* MoveSpeed */
    "Moving Damage / Dodge",        /* MovingDMGStandingDodge */
    "Crowd Control: Max Health",    /* Mutation/CCMaxHealth */
    "Signature: Defense Rating",    /* Mutation/Defense */
    "Low Health: Regeneration",     /* Mutation/HealthProc */
    "Chance to Charm Enemies",      /* Mystic/Charm */
    "Low Health: Invisibility",     /* Mystic/Invisible */
    "When Hit: Regeneration",       /* Mystic/Regen */
    "Revive when Defeated",         /* Omega */
    "Crowd Control: Defense",       /* OnNegStatusApplied */
    "Hit for % of Enemy Health",    /* PctCurrentHealthDmg */
    "Chance to Plague Enemies",     /* Plagued */
    "Durability",                   /* Plus1Durability */
    "Energy Projection",            /* Plus1EnergyProjection */
    "Fighting Skills",              /* Plus1FightingSkills */
    "Intelligence",                 /* Plus1Intelligence */
    "Speed",                        /* Plus1Speed */
    "Strength",                     /* Plus1Strength */
    "Chance for Cosmic Beam",       /* ProcArtifactStarfalltest */
    "Chance to Cause Bleeding",     /* ProcBleed */
    "Chance to Freeze",             /* ProcFreeze */
    "Chance to Burn",               /* ProcIgnite */
    "Ranged Hits Slow Enemies",     /* RangedAttackSlow */
    "Ranged Damage Rating",         /* RangedDamage */
    "Damage Amplification Field",   /* RedOnslaughtDamageHotspot */
    "Summon S.H.I.E.L.D. Agent",    /* ShieldAgentSummon */
    "Signature: Damage Rating",     /* SignatureDamageRating */
    "Critical Bonus per Defeat",    /* SkrullBraveryProc */
    "Chance to Slow",               /* SlowProc */
    "Adapt to Enemy Damage",        /* Spirit/Adapt */
    "Revive when Defeated",         /* Spirit/SelfRez */
    "Chance for Spirit on Hit",     /* Spirit/SpiritOnHit */
    "Maximum Spirit",               /* SpiritMax */
    "Spirit on Basic Hit",          /* SpiritOnDefault */
    "Spirit on Hit",                /* SpiritOnHit */
    "Spirit on Enemy Defeat",       /* SpiritOnKill */
    "Stealth: Crit and Brutal",     /* StealthBuff */
    "Summon Damage Rating",         /* SummonDamage */
    "Brutal Damage Rating",         /* SuperCritDamage */
    "Brutal Strike Rating",         /* SuperCritRating */
    "Deflect Chance",               /* TeamUp/BlockChance */
    "Brutal Strike Chance",         /* TeamUp/BrutalChance */
    "Team-Up Summon Cooldown",      /* TeamUp/Cooldown */
    "Critical Hit Chance",          /* TeamUp/CritChance */
    "Critical Damage",              /* TeamUp/CritDamage */
    "All Damage",                   /* TeamUp/DamageAll */
    "Basic Power Damage",           /* TeamUp/DamageBasic */
    "Special Power Damage",         /* TeamUp/DamageSpecial */
    "Damage Reduction",             /* TeamUp/DefenseAll */
    "Dodge Chance",                 /* TeamUp/DodgeChance */
    "Health Regeneration",          /* TeamUp/HealthRegen */
    "When Attacked: Deflect",       /* Tech/Deflect */
    "Movement Power: Move Speed",   /* Tech/MoveSpeed */
    "Power Use: Maximum Spirit",    /* Tech/SpiritProc */
    "Teleport: Less Area Damage",   /* TeleportPowers */
    "Tenacity",                     /* Tenacity */
    "Damage to Attackers",          /* Thorns */
    "Kaecilius: Stun on Hit 5",     /* UniqueKaeciliusMedalProc */
    "XP, Rare and Special Find",    /* TripleBoost */
};
