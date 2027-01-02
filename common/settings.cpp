#include "wwstd.h"
#include "settings.h"
#include "ini.h"
#include "miscasm.h"

bool TriggerPersistence_Switch = false;

SettingsClass Settings;

SettingsClass::SettingsClass()
{
    /*
    ** Mouse settings
    */
    Mouse.RawInput = true;
    Mouse.Sensitivity = 100;
    Mouse.ControllerEnabled = false;
    Mouse.ControllerPointerSpeed = 10;
    Mouse.WheelZoom = true;
    Options.MouseWheelScrolling = true;
    Options.SkipScoreScreen = false;
    Options.FastAftermathBuild = false;
    Options.GenerateMemoryDump = false;
    Options.DiagnosticLog = false;
    Options.LagWarningTime = 114;
    Options.LagWarningDuration = 3000;
    Options.PlayEnglishIntro = true;
    Options.ShowAllMusic = false;
    Options.GameLanguage = 1;
    Options.UseSmallInfantry = false;
    Options.UseBetaTeslaTank = false;
    Options.UseBetaDestroyer = false;
    Options.UseBetaCruiser = false;
    Options.UseBetaSubmarine = false;
    Options.UseBetaGunboat = false;
    Options.UseDOSInterfaceMod = false;
    Options.ExtendedMissionMenu = false;
    Options.SpectatorCards = false;
    Options.SpectatorTypes = false;
    Options.ReplayDepartures = false;
    Options.ReplayChat = false;
    Options.TriggerPersistence = false;
    Options.ExtraMapColors = false;
    Options.TrueGrayHouse = -1;
    Options.DirtyGreenHouse = -1;
    Options.ExtendedControls = false;
    Options.ExtendedDisplay = false;
    Options.ShowHealthBarOnHover = false;
    Options.ShowHealthAndAmmoNumbers = false;
    Options.ShowTargetingLines = false;
    Options.ScalePowerBar = false;
    Options.ShowPowerMarks = false;
    Options.NoIconForMissingCameo = false;
    Options.FullSidebarCheck = false;
    Options.SoundDistanceFromCenter = false;
    Options.SingleCrushSound = false;
    Options.RadarFixes = false;

    /*
    ** Video settings
    */
    Video.WindowWidth = 640;
    Video.WindowHeight = 400;
    Video.Windowed = false;
    Video.Width = 0;
    Video.Height = 0;
    Video.GameWidth = 640;
    Video.GameHeight = 400;
    Video.Boxing = true;
    Video.BoxingAspectRatio = "16:10";
    Video.FrameLimit = 120;
    Video.InterpolationMode = 2;
    Video.HardwareCursor = false;
    Video.DOSMode = false;
    Video.Scaler = "pixelart";
    Video.Driver = "default";
    Video.PixelFormat = "default";

    /*
    ** Command line settings
    */
    Startup.Minimized = false;
    Startup.NoAudio = false;
    Startup.NoIntro = false;
    Startup.LocalhostOnly = false;
}

void SettingsClass::Load(INIClass& ini)
{
    char buf[128];

    /*
    ** Mouse settings
    */
    Mouse.RawInput = ini.Get_Bool("Mouse", "RawInput", Mouse.RawInput);
    Mouse.Sensitivity = ini.Get_Int("Mouse", "Sensitivity", Mouse.Sensitivity);
    Mouse.ControllerEnabled = ini.Get_Bool("Mouse", "ControllerEnabled", Mouse.ControllerEnabled);
    Mouse.ControllerPointerSpeed = ini.Get_Int("Mouse", "ControllerPointerSpeed", Mouse.ControllerPointerSpeed);
    Mouse.WheelZoom = ini.Get_Bool("Mouse", "MouseWheelZoom", Mouse.WheelZoom);
    /*
    ** Compatibility with CNCNet configuration for this feature
    */
    Options.MouseWheelScrolling = ini.Get_Bool("Options", "MouseWheelScrolling", Options.MouseWheelScrolling);
    Options.MouseWheelScrolling = ini.Get_Bool("Mouse", "MouseWheelScrolling", Options.MouseWheelScrolling);
    Options.SkipScoreScreen = ini.Get_Bool("Options", "SkipScoreScreen", Options.SkipScoreScreen);
    Options.FastAftermathBuild = ini.Get_Bool("Options", "FastAMBuildSpeed", Options.FastAftermathBuild);
    Options.GenerateMemoryDump = ini.Get_Bool("Options", "GenerateMemoryDump", Options.GenerateMemoryDump);
    Options.DiagnosticLog = ini.Get_Bool("Options", "DiagnosticLog", Options.DiagnosticLog);
    Options.LagWarningTime = ini.Get_Int("Options", "LagWarningTime", Options.LagWarningTime);
    Options.LagWarningDuration = ini.Get_Int("Options", "LagWarningDuration", Options.LagWarningDuration);
    Options.PlayEnglishIntro = ini.Get_Bool("Options", "PlayEnglishIntro", Options.PlayEnglishIntro);
    Options.ShowAllMusic = ini.Get_Bool("Options", "ShowAllMusic", Options.ShowAllMusic);
    Options.GameLanguage = ini.Get_Int("Options", "GameLanguage", Options.GameLanguage);
    Options.UseSmallInfantry = ini.Get_Bool("Options", "UseSmallInfantry", Options.UseSmallInfantry);
    Options.UseBetaTeslaTank = ini.Get_Bool("Options", "UseBetaTeslaTank", Options.UseBetaTeslaTank);
    Options.UseBetaDestroyer = ini.Get_Bool("Options", "UseBetaDestroyer", Options.UseBetaDestroyer);
    Options.UseBetaCruiser = ini.Get_Bool("Options", "UseBetaCruiser", Options.UseBetaCruiser);
    Options.UseBetaSubmarine = ini.Get_Bool("Options", "UseBetaSubmarine", Options.UseBetaSubmarine);
    Options.UseBetaGunboat = ini.Get_Bool("Options", "UseBetaGunboat", Options.UseBetaGunboat);
    Options.UseDOSInterfaceMod = ini.Get_Bool("Options", "UseDOSInterfaceMod", Options.UseDOSInterfaceMod);
    Options.ExtendedMissionMenu = ini.Get_Bool("Options", "ExtendedMissionMenu", Options.ExtendedMissionMenu);
    Options.SpectatorCards = ini.Get_Bool("Options", "SpectatorCards", Options.SpectatorCards);
    Options.SpectatorTypes = ini.Get_Bool("Options", "SpectatorTypes", Options.SpectatorTypes);
    Options.ReplayDepartures = ini.Get_Bool("Options", "ReplayDepartures", Options.ReplayDepartures);
    Options.ReplayChat = ini.Get_Bool("Options", "ReplayChat", Options.ReplayChat);
    Options.TriggerPersistence =
        ini.Get_Bool("Options", "TriggerPersistence", Options.TriggerPersistence) || TriggerPersistence_Switch;
    Options.ExtraMapColors = ini.Get_Bool("Options", "ExtraMapColors", Options.ExtraMapColors);
    Options.TrueGrayHouse = ini.Get_Int("Options", "TrueGrayHouse", Options.TrueGrayHouse);
    Options.DirtyGreenHouse = ini.Get_Int("Options", "DirtyGreenHouse", Options.DirtyGreenHouse);
    Options.ExtendedControls = ini.Get_Bool("Options", "ExtendedControls", Options.ExtendedControls);
    Options.ExtendedDisplay = ini.Get_Bool("Options", "ExtendedDisplay", Options.ExtendedDisplay);
    Options.ShowHealthBarOnHover = ini.Get_Bool("Options", "ShowHealthBarOnHover", Options.ShowHealthBarOnHover);
    Options.ShowHealthAndAmmoNumbers =
        ini.Get_Bool("Options", "ShowHealthAndAmmoNumbers", Options.ShowHealthAndAmmoNumbers);
    Options.ShowTargetingLines = ini.Get_Bool("Options", "ShowTargetingLines", Options.ShowTargetingLines);
    Options.ScalePowerBar = ini.Get_Bool("Options", "ScalePowerBar", Options.ScalePowerBar);
    Options.ShowPowerMarks = ini.Get_Bool("Options", "ShowPowerMarks", Options.ShowPowerMarks);
    Options.NoIconForMissingCameo =
        ini.Get_Bool("Options", "NoIconForMissingCameo", Options.NoIconForMissingCameo);
    Options.FullSidebarCheck = ini.Get_Bool("Options", "FullSidebarCheck", Options.FullSidebarCheck);
    Options.SoundDistanceFromCenter =
        ini.Get_Bool("Options", "SoundDistanceFromCenter", Options.SoundDistanceFromCenter);
    Options.SingleCrushSound = ini.Get_Bool("Options", "SingleCrushSound", Options.SingleCrushSound);
    Options.RadarFixes = ini.Get_Bool("Options", "RadarFixes", Options.RadarFixes);

    /*
    ** Video settings
    */
    Video.WindowWidth = ini.Get_Int("Video", "WindowWidth", Video.WindowWidth);
    Video.WindowHeight = ini.Get_Int("Video", "WindowHeight", Video.WindowHeight);
    Video.Windowed = ini.Get_Bool("Video", "Windowed", Video.Windowed);
    Video.Boxing = ini.Get_Bool("Video", "Boxing", Video.Boxing);
    Video.BoxingAspectRatio = ini.Get_String("Video", "BoxingAspectRatio", Video.BoxingAspectRatio);
    Video.Width = ini.Get_Int("Video", "Width", Video.Width);
    Video.Height = ini.Get_Int("Video", "Height", Video.Height);
    Video.GameWidth = ini.Get_Int("Video", "GameWidth", Video.GameWidth);
    Video.GameHeight = ini.Get_Int("Video", "GameHeight", Video.GameHeight);
    Video.FrameLimit = ini.Get_Int("Video", "FrameLimit", ini.Get_Int("Video", "MaxFPS", Video.FrameLimit));
    Video.HardwareCursor = ini.Get_Bool("Video", "HardwareCursor", Video.HardwareCursor);
    Video.DOSMode = ini.Get_Bool("Video", "DOSMode", Video.DOSMode);
    Video.Scaler = ini.Get_String("Video", "Scaler", Video.Scaler);
    Video.Driver = ini.Get_String("Video", "Driver", Video.Driver);
    Video.PixelFormat = ini.Get_String("Video", "PixelFormat", Video.PixelFormat);

    /*
    ** VQA and WSA interpolation mode 0 = scanlines, 1 = vertical doubling, 2 = linear
    */
    Video.InterpolationMode = Bound(ini.Get_Int("Video", "InterpolationMode", Video.InterpolationMode), 0, 2);

    /*
    ** Boxing and raw input require software cursor.
    */
    if (Video.Boxing || Mouse.RawInput || Mouse.ControllerEnabled) {
        Video.HardwareCursor = false;
    }

    ini.Get_String("Video", "ButtonStyle", "Default", buf, sizeof(buf));
    if (!stricmp(buf, "Gold")) {
        Video.ButtonStyle = 1;
    } else if (!stricmp(buf, "Classic") || !stricmp(buf, "DOS")) {
        Video.ButtonStyle = 0;
    } else {
        Video.ButtonStyle = -1;
    }
}

void SettingsClass::Save(INIClass& ini)
{
    /*
    ** Mouse settings
    */
    ini.Put_Bool("Mouse", "RawInput", Mouse.RawInput);
    ini.Put_Int("Mouse", "Sensitivity", Mouse.Sensitivity);
    ini.Put_Bool("Mouse", "ControllerEnabled", Mouse.ControllerEnabled);
    ini.Put_Int("Mouse", "ControllerPointerSpeed", Mouse.ControllerPointerSpeed);
    ini.Put_Bool("Mouse", "MouseWheelZoom", Mouse.WheelZoom);
    ini.Put_Bool("Mouse", "MouseWheelScrolling", Options.MouseWheelScrolling);

    /*
    ** Video settings
    */
    ini.Put_Int("Video", "WindowWidth", Video.WindowWidth);
    ini.Put_Int("Video", "WindowHeight", Video.WindowHeight);
    ini.Put_Bool("Video", "Windowed", Video.Windowed);
    ini.Put_Bool("Video", "Boxing", Video.Boxing);
    ini.Put_String("Video", "BoxingAspectRatio", Video.BoxingAspectRatio);
    ini.Put_Int("Video", "Width", Video.Width);
    ini.Put_Int("Video", "Height", Video.Height);
    ini.Put_Int("Video", "GameWidth", Video.GameWidth);
    ini.Put_Int("Video", "GameHeight", Video.GameHeight);
    ini.Put_Int("Video", "FrameLimit", Video.FrameLimit);
    ini.Put_Bool("Video", "HardwareCursor", Video.HardwareCursor);
    ini.Put_Bool("Video", "DOSMode", Video.DOSMode);
    ini.Put_String("Video", "Scaler", Video.Scaler);
    ini.Put_String("Video", "Driver", Video.Driver);
    ini.Put_String("Video", "PixelFormat", Video.PixelFormat);

    /*
    ** VQA and WSA interpolation mode 0 = scanlines, 1 = vertical doubling, 2 = linear
    */
    ini.Put_Int("Video", "InterpolationMode", Video.InterpolationMode);

    ini.Put_String(
        "Video", "ButtonStyle", Video.ButtonStyle == -1 ? "Default" : (Video.ButtonStyle == 1 ? "Gold" : "Classic"));
}
