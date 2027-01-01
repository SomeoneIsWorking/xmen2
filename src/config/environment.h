#pragma once

namespace x2::config {

/* The complete .env whitelist: bootstrap inputs, bounded diagnostics, and
 * compatibility names consumed by runtime_cvars. Runtime behavior is read
 * through runtime_cvars/settings rather than this registry; callers cannot
 * turn an arbitrary string into a process-environment read. */
enum class ConfigOverride {
  Display,
  GamePcDir,
  Assets,
  BootCmdTrace,
  BootMap,
  DrawObj,
  DrawRange,
  DrawTextures,
  EpCount,
  ExitRing,
  Files,
  FmvProbe,
  FrameDump,
  FrameTable,
  GpuDebug,
  Heartbeat,
  HotEp,
  InputFifo,
  InputScript,
  LightLog,
  LightAddress,
  LightDump,
  LightDumpMin,
  LightDumpSkip,
  LightRaw,
  LightSurvey,
  LightSurveyEvery,
  MaterialDump,
  MaxFrames,
  NativeFmv,
  OpenSuSocket,
  PadGlyphProbe,
  PhysicalMemoryMb,
  Profile,
  PromptGlyphs,
  Quantum,
  SaveDir,
  SaveTrace,
  StateBlockDump,
  Scripts,
  SecurityWatch,
  SelectorProbe,
  SelectorTexture,
  Shot,
  ShotAfterFile,
  ShotEvery,
  ShotKeep,
  ShotMinDraws,
  ShotVertexShader,
  Spin,
  StackCheck,
  TextureLevels,
  TextureLuma,
  TextureLumaAll,
  TextureProbe,
  TextScale,
  Unbounded,
  Unpaced,
  Verbose,
  VirtualPad,
  VirtualPadDevice,
  VirtualPadId,
  VulkanDriverFiles,
  VulkanIcdFilenames,
  VsConstants,
  Watch,
  WatchLog,
  WatchMemory,
  WatchMax,
  WatchSelftest,
  Fault,
  FaultStack,
  FaultSelftest,
  /* SDL's driver; `dummy` keeps a hidden run on SDL's real-cadence clock. */
  SdlAudioDriver,
  LogDir,
  /* RecompLauncher's folder for everything this game writes. */
  LauncherData,
  Count
};

const char *config_override_get(ConfigOverride variable);
int config_override_set(ConfigOverride variable, const char *value,
                        int overwrite);
int config_override_unset(ConfigOverride variable);
int config_override_from_name(const char *name, ConfigOverride *variable);
const char *config_override_name(ConfigOverride variable);

/* The environment the retail CRT and Win32 calls see: the guest's own, empty
 * when the game starts. The player's variables are not in it, and nothing the
 * guest sets reaches this process or a program it starts. */
using GuestEnvironmentVisitor = void (*)(const char *entry, void *user);
const char *guest_environment_get(const char *name);
int guest_environment_set(const char *name, const char *value);
void guest_environment_visit(GuestEnvironmentVisitor visitor, void *user);

} // namespace x2::config
