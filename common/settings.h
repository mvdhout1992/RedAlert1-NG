#ifndef SETTINGS_H
#define SETTINGS_H

extern bool TriggerPersistence_Switch;

#include <string>
class INIClass;

class SettingsClass
{
public:
    SettingsClass();

    void Load(INIClass& ini);
    void Save(INIClass& ini);

    struct
    {
        bool RawInput;
        int Sensitivity;
        bool ControllerEnabled;
        int ControllerPointerSpeed;
        bool WheelZoom;
    } Mouse;

    struct
    {
        int WindowWidth;
        int WindowHeight;
        bool Windowed;
        bool Boxing;
        std::string BoxingAspectRatio;
        int Width;
        int Height;
        int GameWidth;
        int GameHeight;
        int FrameLimit;
        int InterpolationMode;
        bool HardwareCursor;
        bool DOSMode;
        int ButtonStyle;
        std::string Scaler;
        std::string Driver;
        std::string PixelFormat;
    } Video;

    struct
    {
        bool MouseWheelScrolling;
        bool SkipScoreScreen;    // Red Alert: never show the score screen?
        bool GenerateMemoryDump; // Red Alert on Windows: also save all memory if the game crashes?
        bool DiagnosticLog;      // Red Alert: write RA_DIAG.LOG with local startup/crash diagnostics?
        bool FastAftermathBuild; // Red Alert: full multiple factory bonus with Aftermath units, offline only?
        int LagWarningTime;      // Red Alert: how soon to name the player who causes lag, 120 is at once.
        int LagWarningDuration;  // Red Alert: shortest time to show that name in milliseconds, 0 to turn it off.
        bool PlayEnglishIntro;   // Red Alert: play the startup movie?
        bool ShowAllMusic;       // Red Alert: play all songs, whatever the side or the mission?
        int GameLanguage;        // Red Alert: number of the language pack to load, 1 for none.

        /*
        ** Red Alert: replace artwork with that of an optional data file.
        */
        bool UseSmallInfantry;
        bool UseBetaTeslaTank;
        bool UseBetaDestroyer;
        bool UseBetaCruiser;
        bool UseBetaSubmarine;
        bool UseBetaGunboat;
        bool UseDOSInterfaceMod;
        bool ExtendedMissionMenu; // Red Alert: one mission menu with tabs for expansions, custom and bonus missions.
        bool SpectatorCards;     // Red Alert: draw spectator statistics as player cards? Off by default.
        bool SpectatorTypes;     // Red Alert: draw spectator statistics per unit type? Off by default.
        bool ReplayDepartures;   // Red Alert: mark players lost by a recorded REMOVE_PLAYER event in replays?
        bool ReplayChat;         // Red Alert: record public multiplayer chat in replays? Off by default.
        bool TriggerPersistence; // Red Alert: save/load disabled triggers in a .TGD sidecar, normal single player? Off by default.
        bool ExtraMapColors;     // Red Alert: replace two extra player colors with True Gray and Dirty Green? Off by default.
        int TrueGrayHouse;       // Red Alert: local house ID shown in True Gray, -1 for none.
        int DirtyGreenHouse;     // Red Alert: local house ID shown in Dirty Green, -1 for none.

        /* RedAlert1-NG port controls: local input extensions, off by default. */
        bool ExtendedControls;

        /*
        ** Red Alert: optional visual and interface improvements. ExtendedDisplay turns all of
        ** these on; each one can also be enabled on its own.
        */
        bool ExtendedDisplay;
        bool ShowHealthBarOnHover;
        bool ShowHealthAndAmmoNumbers;
        bool ShowTargetingLines;
        bool ScalePowerBar;
        bool ShowPowerMarks;
        bool NoIconForMissingCameo;
        bool FullSidebarCheck;
        bool SoundDistanceFromCenter;
        bool SingleCrushSound;
        bool RadarFixes;
    } Options;

    /*
    ** Set by command line switches, these are never read from or written to the ini file.
    */
    struct
    {
        bool Minimized;
        bool NoAudio;
        bool NoIntro;
        bool LocalhostOnly;
    } Startup;
};

extern SettingsClass Settings;

#endif
