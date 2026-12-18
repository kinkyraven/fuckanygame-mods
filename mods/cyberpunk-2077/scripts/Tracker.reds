@addField(PlayerPuppet)
public let sexMods: ref<SexModsTracker>;

// The callback provides a game-thread heartbeat. Only state reports refresh movement and status.
public class SexModsFrameCallback extends DelayCallback {
  public let tracker: wref<SexModsTracker>;

  public func Call() -> Void {
    if IsDefined(this.tracker) {
      this.tracker.OnFrame();
    }
  }
}

public class SexModsTracker extends IScriptable {
  private let player: wref<PlayerPuppet>;
  private let running: Bool;
  private let lastActive: Bool;
  private let stateDirty: Bool;
  private let lastStateTime: Float;
  private let callback: ref<SexModsFrameCallback>;
  private let menuBoard: wref<IBlackboard>;
  private let photoBoard: wref<IBlackboard>;
  private let weaponBoard: wref<IBlackboard>;
  private let menuListener: ref<CallbackHandle>;
  private let photoListener: ref<CallbackHandle>;
  private let weaponListener: ref<CallbackHandle>;

  public func Start(player: wref<PlayerPuppet>) -> Void {
    if this.running || !IsDefined(player) {
      return;
    }
    this.player = player;
    this.running = true;
    this.stateDirty = true;
    this.EnsureBoards();
    this.callback = new SexModsFrameCallback();
    this.callback.tracker = this;
    this.ReportState();
    this.ScheduleFrame();
  }

  public func Stop() -> Void {
    if !this.running {
      return;
    }
    this.running = false;
    if IsDefined(this.menuBoard) && IsDefined(this.menuListener) {
      this.menuBoard.UnregisterListenerBool(GetAllBlackboardDefs().UI_System.IsInMenu, this.menuListener);
    }
    if IsDefined(this.photoBoard) && IsDefined(this.photoListener) {
      this.photoBoard.UnregisterListenerBool(GetAllBlackboardDefs().PhotoMode.IsActive, this.photoListener);
    }
    if IsDefined(this.weaponBoard) && IsDefined(this.weaponListener) {
      this.weaponBoard.UnregisterListenerVariant(GetAllBlackboardDefs().UI_ActiveWeaponData.ShootEvent, this.weaponListener);
    }
    this.CloseGate();
    this.callback = null;
    this.player = null;
  }

  public func OnFrame() -> Void {
    let active: Bool;
    let now: Float;
    if !this.running || !IsDefined(this.player) {
      return;
    }
    active = this.IsActive();
    SexModsFrame(active);
    now = EngineTime.ToFloat(GameInstance.GetEngineTime(this.player.GetGame()));
    if (active && !this.lastActive) || (!active && this.lastActive) || this.stateDirty || now < this.lastStateTime || now - this.lastStateTime >= 0.25 {
      this.ReportState();
    }
    this.ScheduleFrame();
  }

  public func AcceptEvents() -> Bool {
    if !this.IsActive() {
      this.CloseGate();
      return false;
    }
    SexModsFrame(true);
    if !this.lastActive {
      this.ReportState();
    }
    return true;
  }

  public func StatusChanged() -> Void {
    this.stateDirty = true;
  }

  public func GateChanged() -> Void {
    if !this.IsActive() {
      this.CloseGate();
    } else {
      this.stateDirty = true;
    }
  }

  public func CloseGate() -> Void {
    this.lastActive = false;
    this.stateDirty = true;
    SexModsFrame(false);
    SexModsState(false, 0.0, false, 0);
  }

  private func ScheduleFrame() -> Void {
    GameInstance.GetDelaySystem(this.player.GetGame()).DelayCallbackNextFrame(this.callback);
  }

  private func IsActive() -> Bool {
    let time: ref<TimeSystem>;
    if !this.running || !IsDefined(this.player) || this.player.IsDead() {
      return false;
    }
    this.EnsureBoards();
    time = GameInstance.GetTimeSystem(this.player.GetGame());
    if !IsDefined(time) || time.IsPausedState() || time.IsTimeDilationActive(n"UI_TutorialPopup") {
      return false;
    }
    // Unknown UI state keeps output stopped until the boards are ready.
    if !IsDefined(this.menuBoard) || !IsDefined(this.photoBoard) {
      return false;
    }
    return !this.menuBoard.GetBool(GetAllBlackboardDefs().UI_System.IsInMenu)
      && !this.photoBoard.GetBool(GetAllBlackboardDefs().PhotoMode.IsActive);
  }

  private func EnsureBoards() -> Void {
    let boards: ref<BlackboardSystem> = GameInstance.GetBlackboardSystem(this.player.GetGame());
    if !IsDefined(boards) {
      return;
    }
    if !IsDefined(this.menuBoard) {
      this.menuBoard = boards.Get(GetAllBlackboardDefs().UI_System);
      if IsDefined(this.menuBoard) {
        this.menuListener = this.menuBoard.RegisterListenerBool(GetAllBlackboardDefs().UI_System.IsInMenu, this, n"OnMenuChanged");
      }
    }
    if !IsDefined(this.photoBoard) {
      this.photoBoard = boards.Get(GetAllBlackboardDefs().PhotoMode);
      if IsDefined(this.photoBoard) {
        this.photoListener = this.photoBoard.RegisterListenerBool(GetAllBlackboardDefs().PhotoMode.IsActive, this, n"OnPhotoChanged");
      }
    }
    if !IsDefined(this.weaponBoard) {
      this.weaponBoard = boards.Get(GetAllBlackboardDefs().UI_ActiveWeaponData);
      if IsDefined(this.weaponBoard) {
        this.weaponListener = this.weaponBoard.RegisterListenerVariant(GetAllBlackboardDefs().UI_ActiveWeaponData.ShootEvent, this, n"OnShoot");
      }
    }
  }

  private func ReportState() -> Void {
    let active: Bool = this.IsActive();
    let speed: Float = 0.0;
    let dots: Int32 = 0;
    let velocity: Vector4;
    this.lastActive = active;
    this.stateDirty = false;
    SexModsFrame(active);
    if !IsDefined(this.player) {
      SexModsState(false, 0.0, false, 0);
      return;
    }
    this.lastStateTime = EngineTime.ToFloat(GameInstance.GetEngineTime(this.player.GetGame()));
    if !active {
      SexModsState(false, 0.0, false, 0);
      return;
    }
    if !VehicleComponent.IsMountedToVehicle(this.player.GetGame(), this.player) {
      velocity = this.player.GetVelocity();
      speed = Vector4.Length2D(velocity) + MaxF(0.0, velocity.Z);
    }
    if StatusEffectSystem.ObjectHasStatusEffectOfType(this.player, gamedataStatusEffectType.Burning) {
      dots += 1;
    }
    if StatusEffectSystem.ObjectHasStatusEffectOfType(this.player, gamedataStatusEffectType.Electrocuted) {
      dots += 2;
    }
    if StatusEffectSystem.ObjectHasStatusEffectOfType(this.player, gamedataStatusEffectType.Poisoned) {
      dots += 4;
    }
    if StatusEffectSystem.ObjectHasStatusEffectOfType(this.player, gamedataStatusEffectType.Bleeding) {
      dots += 8;
    }
    SexModsState(true, speed, this.player.IsInCombat(), dots);
  }

  protected cb func OnMenuChanged(value: Bool) -> Bool {
    this.GateChanged();
    return true;
  }

  protected cb func OnPhotoChanged(value: Bool) -> Bool {
    this.GateChanged();
    return true;
  }

  protected cb func OnShoot(value: Variant) -> Bool {
    if this.AcceptEvents() {
      SexModsShot();
    }
    return true;
  }
}
