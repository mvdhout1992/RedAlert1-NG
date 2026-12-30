#ifndef SETTINGS_H
#define SETTINGS_H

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
        bool FastAftermathBuild; // Red Alert: full multiple factory bonus with Aftermath units, offline only?
        int LagWarningTime;      // Red Alert: how soon to name the player who causes lag, 120 is at once.
        int LagWarningDuration;  // Red Alert: shortest time to show that name in milliseconds, 0 to turn it off.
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
