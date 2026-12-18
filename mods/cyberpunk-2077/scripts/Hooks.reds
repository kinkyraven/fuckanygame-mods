@wrapMethod(PlayerPuppet)
protected cb func OnGameAttached() -> Bool {
  let result: Bool = wrappedMethod();
  if IsDefined(this.sexMods) {
    this.sexMods.Stop();
  }
  this.sexMods = new SexModsTracker();
  this.sexMods.Start(this);
  return result;
}

@wrapMethod(PlayerPuppet)
protected cb func OnDetach() -> Bool {
  // Detach must stop output before the original callback releases game systems.
  if IsDefined(this.sexMods) {
    this.sexMods.Stop();
    this.sexMods = null;
  }
  return wrappedMethod();
}

@wrapMethod(PlayerPuppet)
protected cb func OnDeath(evt: ref<gameDeathEvent>) -> Bool {
  let result: Bool = wrappedMethod(evt);
  if IsDefined(this.sexMods) {
    this.sexMods.CloseGate();
  }
  return result;
}

@wrapMethod(ScriptedPuppet)
protected cb func OnDamageReceived(evt: ref<gameDamageReceivedEvent>) -> Bool {
  let result: Bool = wrappedMethod(evt);
  let player: ref<PlayerPuppet>;
  let hit: ref<gameHitEvent>;
  let kind: String;
  let facing: Float = 0.0;
  let height: Float = -1.0;
  let maxHealth: Float;
  let instigator: wref<GameObject>;
  let label: String = "";
  let location: String = "body";
  if !this.IsPlayer() || !IsDefined(evt) || evt.totalDamageReceived <= 0.0 {
    return result;
  }
  player = this as PlayerPuppet;
  if !IsDefined(player) || !IsDefined(player.sexMods) || !player.sexMods.AcceptEvents() {
    return result;
  }
  hit = evt.hitEvent;
  if !IsDefined(hit) || !IsDefined(hit.attackData) || AttackData.IsDoT(hit.attackData) || hit.attackData.HasFlag(hitFlag.BleedingDot) {
    return result;
  }
  kind = SexModsClassification.HitType(hit);
  if SexModsClassification.CanLean(hit) {
    facing = SexModsClassification.Facing(player, hit);
    height = SexModsClassification.Height(player, hit);
    location = SexModsClassification.Location(hit);
    SexModsLog("Hit calibration: location=" + location + " facing=" + FloatToString(facing) + " height=" + FloatToString(height));
  }
  instigator = hit.attackData.GetInstigator();
  if IsDefined(instigator) {
    label = instigator.GetDisplayName();
  }
  maxHealth = GameInstance.GetStatPoolsSystem(player.GetGame()).GetStatPoolMaxPointValue(Cast(player.GetEntityID()), gamedataStatPoolType.Health);
  SexModsHit(kind, evt.totalDamageReceived, maxHealth, facing, height, label, location);
  return result;
}

@wrapMethod(ScriptedPuppet)
protected cb func OnDamageDealt(evt: ref<gameTargetDamageEvent>) -> Bool {
  let result: Bool = wrappedMethod(evt);
  let player: ref<PlayerPuppet>;
  let target: ref<ScriptedPuppet>;
  let maxHealth: Float;
  let crit: Bool;
  if !this.IsPlayer() || !IsDefined(evt) || evt.damage <= 0.0 {
    return result;
  }
  player = this as PlayerPuppet;
  target = evt.target as ScriptedPuppet;
  if !IsDefined(player) || !IsDefined(player.sexMods) || !player.sexMods.AcceptEvents() || !IsDefined(target) || target == player {
    return result;
  }
  maxHealth = GameInstance.GetStatPoolsSystem(player.GetGame()).GetStatPoolMaxPointValue(Cast(target.GetEntityID()), gamedataStatPoolType.Health);
  if maxHealth <= 0.0 || !IsDefined(evt.attackData) {
    return result;
  }
  crit = evt.attackData.HasFlag(hitFlag.CriticalHit) || evt.attackData.HasFlag(hitFlag.Headshot) || evt.attackData.HasFlag(hitFlag.WeakspotHit);
  SexModsDealt(evt.damage / maxHealth, crit);
  return result;
}

@wrapMethod(PlayerPuppet)
protected cb func OnTargetNeutraliziedEvent(evt: ref<TargetNeutraliziedEvent>) -> Bool {
  let result: Bool = wrappedMethod(evt);
  if IsDefined(this.sexMods) && this.sexMods.AcceptEvents() {
    SexModsKill();
  }
  return result;
}

@wrapMethod(PlayerPuppet)
protected cb func OnStatusEffectApplied(evt: ref<ApplyStatusEffectEvent>) -> Bool {
  let result: Bool = wrappedMethod(evt);
  let key: String;
  if !IsDefined(this.sexMods) || !IsDefined(evt) || !IsDefined(evt.staticData) {
    return result;
  }
  if SexModsClassification.IsPainStatus(evt.staticData.StatusEffectType().Type()) {
    this.sexMods.StatusChanged();
  }
  if evt.isNewApplication && !evt.isAppliedOnSpawn && StatusEffectSystem.ObjectHasStatusEffect(this, evt.staticData.GetID()) && this.sexMods.AcceptEvents() {
    key = SexModsClassification.BoostKey(evt.staticData);
    if StrLen(key) > 0 {
      SexModsBoost(key);
    }
  }
  return result;
}

@wrapMethod(PlayerPuppet)
protected cb func OnStatusEffectRemoved(evt: ref<RemoveStatusEffect>) -> Bool {
  let result: Bool = wrappedMethod(evt);
  if IsDefined(this.sexMods) && IsDefined(evt) && IsDefined(evt.staticData) && SexModsClassification.IsPainStatus(evt.staticData.StatusEffectType().Type()) {
    this.sexMods.StatusChanged();
  }
  return result;
}

// Tutorial time dilation can stop game callbacks, so report its gate edge immediately.
@wrapMethod(TutorialPopupGameController)
private func PauseGame(value: Bool) -> Void {
  let player: ref<PlayerPuppet>;
  wrappedMethod(value);
  player = this.GetPlayerControlledObject() as PlayerPuppet;
  if IsDefined(player) && IsDefined(player.sexMods) {
    player.sexMods.GateChanged();
  }
}

public class SexModsClassification extends IScriptable {
  public static func Location(hit: ref<gameHitEvent>) -> String {
    let data: ref<HitShapeUserDataBase>;
    if ArraySize(hit.hitRepresentationResult.hitShapes) == 0 {
      return "body";
    }
    data = hit.hitRepresentationResult.hitShapes[0].userData as HitShapeUserDataBase;
    if !IsDefined(data) {
      return "body";
    }
    switch HitShapeUserDataBase.GetHitReactionZone(data) {
      case EHitReactionZone.Head:
        return "head";
      case EHitReactionZone.ChestLeft:
      case EHitReactionZone.ChestRight:
        return "chest";
      case EHitReactionZone.Abdomen:
        return "belly";
      case EHitReactionZone.ArmLeft:
      case EHitReactionZone.ArmRight:
        return "arms";
      case EHitReactionZone.HandLeft:
      case EHitReactionZone.HandRight:
        return "hands";
      case EHitReactionZone.LegLeft:
      case EHitReactionZone.LegRight:
        return "legs";
      default:
        return "body";
    }
    return "body";
  }

  public static func DominantDamage(hit: ref<gameHitEvent>) -> gamedataDamageType {
    let damage: gamedataDamageType;
    if !IsDefined(hit.attackComputed) {
      return gamedataDamageType.Physical;
    }
    damage = hit.attackComputed.GetDominatingDamageType();
    if hit.attackComputed.GetAttackValue(damage) <= 0.0 {
      return gamedataDamageType.Physical;
    }
    return damage;
  }

  public static func DamageType(damage: gamedataDamageType, fallback: String) -> String {
    switch damage {
      case gamedataDamageType.Thermal:
        return "burn";
      case gamedataDamageType.Electric:
        return "shock";
      case gamedataDamageType.Chemical:
        return "poison";
      default:
        return fallback;
    }
  }

  public static func HitType(hit: ref<gameHitEvent>) -> String {
    let attack: gamedataAttackType = hit.attackData.GetAttackType();
    let damage: gamedataDamageType = SexModsClassification.DominantDamage(hit);
    let weapon: wref<WeaponObject>;
    let itemType: gamedataItemType;
    if EnumInt(attack) == EnumInt(gamedataAttackType.Explosion) {
      return "explosion";
    }
    if EnumInt(attack) == EnumInt(gamedataAttackType.PressureWave) {
      if SexModsClassification.IsFall(hit) {
        return "crush";
      }
      return "blunt";
    }
    if EnumInt(attack) == EnumInt(gamedataAttackType.Hack) {
      return SexModsClassification.DamageType(damage, "shock");
    }
    if EnumInt(attack) == EnumInt(gamedataAttackType.Effect) || EnumInt(attack) == EnumInt(gamedataAttackType.ForceKill) {
      return SexModsClassification.DamageType(damage, "blunt");
    }
    if EnumInt(damage) != EnumInt(gamedataDamageType.Physical) {
      return SexModsClassification.DamageType(damage, "blunt");
    }
    if AttackData.IsWhip(attack) {
      return "whip";
    }
    if AttackData.IsMelee(attack) || EnumInt(attack) == EnumInt(gamedataAttackType.GuardBreak) {
      weapon = hit.attackData.GetWeapon();
      if IsDefined(weapon) {
        itemType = RPGManager.GetItemType(weapon.GetItemID());
        if weapon.IsBlade() || EnumInt(itemType) == EnumInt(gamedataItemType.Wea_ShortBlade) || EnumInt(itemType) == EnumInt(gamedataItemType.Wea_Knife) || EnumInt(itemType) == EnumInt(gamedataItemType.Wea_Axe) {
          return "slash";
        }
      }
      return "blunt";
    }
    return "pierce";
  }

  public static func CanLean(hit: ref<gameHitEvent>) -> Bool {
    let attack: gamedataAttackType = hit.attackData.GetAttackType();
    return EnumInt(attack) != EnumInt(gamedataAttackType.Explosion) && EnumInt(attack) != EnumInt(gamedataAttackType.PressureWave)
      && EnumInt(attack) != EnumInt(gamedataAttackType.Hack) && EnumInt(attack) != EnumInt(gamedataAttackType.Effect) && EnumInt(attack) != EnumInt(gamedataAttackType.ForceKill);
  }

  public static func IsFall(hit: ref<gameHitEvent>) -> Bool {
    let definition: ref<IAttack> = hit.attackData.GetAttackDefinition();
    let record: wref<Attack_Record>;
    let id: TweakDBID;
    if !IsDefined(definition) {
      return false;
    }
    record = definition.GetRecord();
    if !IsDefined(record) {
      return false;
    }
    id = record.GetID();
    return id == t"Attacks.HardLanding" || id == t"Attacks.VeryHardLanding" || id == t"Attacks.DeathLanding";
  }

  public static func Facing(player: wref<PlayerPuppet>, hit: ref<gameHitEvent>) -> Float {
    let instigator: wref<GameObject> = hit.attackData.GetInstigator();
    let direction: Vector4 = hit.hitDirection;
    let forward: Vector4 = player.GetWorldForward();
    let length: Float;
    if IsDefined(instigator) && instigator != player {
      direction = player.GetWorldPosition() - instigator.GetWorldPosition();
      if Vector4.Length2D(direction) < 0.05 {
        direction = hit.hitDirection;
      }
    }
    direction.Z = 0.0;
    direction.W = 0.0;
    forward.Z = 0.0;
    forward.W = 0.0;
    length = Vector4.Length2D(direction);
    if length < 0.001 || Vector4.Length2D(forward) < 0.001 {
      return 0.0;
    }
    return ClampF(Vector4.Dot(Vector4.Normalize(direction), Vector4.Normalize(forward)), -1.0, 1.0);
  }

  public static func Height(player: wref<PlayerPuppet>, hit: ref<gameHitEvent>) -> Float {
    let height: Float;
    if VehicleComponent.IsMountedToVehicle(player.GetGame(), player) || EnumInt(PlayerPuppet.GetCurrentLocomotionState(player)) == EnumInt(gamePSMLocomotionStates.Crouch) {
      return -1.0;
    }
    if ArraySize(hit.hitRepresentationResult.hitShapes) > 0 {
      height = SexModsClassification.PointHeight(player, hit.hitRepresentationResult.hitShapes[0].result.hitPositionEnter);
      if height >= 0.0 {
        return height;
      }
    }
    return SexModsClassification.PointHeight(player, hit.hitPosition);
  }

  private static func PointHeight(player: wref<PlayerPuppet>, point: Vector4) -> Float {
    let delta: Vector4;
    // Missing points are commonly zero. Reject them before calculating an offset.
    if point.X == 0.0 && point.Y == 0.0 && point.Z == 0.0 {
      return -1.0;
    }
    delta = point - player.GetWorldPosition();
    if Vector4.Length2D(delta) > 0.8 || delta.Z < 0.0 || delta.Z > 3.0 {
      return -1.0;
    }
    return delta.Z;
  }

  public static func IsPainStatus(status: gamedataStatusEffectType) -> Bool {
    return EnumInt(status) == EnumInt(gamedataStatusEffectType.Burning) || EnumInt(status) == EnumInt(gamedataStatusEffectType.Electrocuted)
      || EnumInt(status) == EnumInt(gamedataStatusEffectType.Poisoned) || EnumInt(status) == EnumInt(gamedataStatusEffectType.Bleeding);
  }

  public static func BoostKey(effect: wref<StatusEffect_Record>) -> String {
    let tags: array<CName> = effect.GameplayTags();
    let status: gamedataStatusEffectType = effect.StatusEffectType().Type();
    let id: TweakDBID = effect.GetID();
    if ArrayContains(tags, n"UsedHealingItemOrCyberwareStatusEffect") {
      return "heal";
    }
    if ArrayContains(tags, n"PlayerResurrection") {
      return "revive";
    }
    if EnumInt(status) == EnumInt(gamedataStatusEffectType.Sandevistan) {
      return "sandevistan";
    }
    if EnumInt(status) == EnumInt(gamedataStatusEffectType.Berserk) {
      return "berserk";
    }
    if id == t"BaseStatusEffect.HealthBooster" || id == t"BaseStatusEffect.Blackmarket_HealthBooster"
      || id == t"BaseStatusEffect.StaminaBooster" || id == t"BaseStatusEffect.Blackmarket_StaminaBooster"
      || id == t"BaseStatusEffect.MemoryBooster" || id == t"BaseStatusEffect.Blackmarket_MemoryBooster"
      || id == t"BaseStatusEffect.CarryCapacityBooster" || id == t"BaseStatusEffect.Blackmarket_CarryCapacityBooster"
      || id == t"BaseStatusEffect.OxyBooster" {
      return "booster";
    }
    return "";
  }
}
