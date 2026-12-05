using CommunityToolkit.Mvvm.ComponentModel;
using TiSpeech;

namespace OpenTalkIt.ViewModels;

public partial class ParameterControlViewModel : ViewModelBase
{
    [ObservableProperty] private TiF0Style _pitchQuality = TiF0Style.Natural;
    [ObservableProperty] private TiVoicingMode _vocalEffort = TiVoicingMode.Normal;
    [ObservableProperty] private TiLanguage _language = TiLanguage.English;

    /// <summary>
    /// Whether the speech backend can voice Russian: the managed front end
    /// loaded and the native engine can synthesise its carrier language.
    /// </summary>
    public bool IsRussianAvailable { get; init; }

    public string RussianToolTip => IsRussianAvailable
        ? "Russian, read by the Talk It! voices. Mark a stress with + before the vowel: зам+ок."
        : "Russian needs the native engine with English synthesis data.";

}