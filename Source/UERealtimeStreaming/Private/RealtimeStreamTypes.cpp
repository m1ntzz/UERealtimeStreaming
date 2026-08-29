#include "RealtimeStreamTypes.h"
#include "Internationalization/Regex.h"

bool ParseRealtimeStreamURL(const FString& StreamURL, FRealtimeStreamURLParts& OutParts, FString& OutError)
{
    // The embedded server needs one explicit port plus the ZLMediaKit app/stream path.
    // Bracketed IPv6 literals are accepted so the original URL remains directly usable.
    const FRegexPattern Pattern(TEXT("^rtsp://(\\[[0-9A-Fa-f:.]+\\]|[A-Za-z0-9._-]+):([0-9]{1,5})/([A-Za-z0-9_-]+)/([A-Za-z0-9_-]+)/?$"));
    FRegexMatcher Matcher(Pattern, StreamURL);
    if (!Matcher.FindNext())
    {
        OutError = TEXT("StreamURL must use rtsp://host:port/app/stream; app and stream may contain only letters, digits, '_' and '-'.");
        return false;
    }

    const int32 Port = FCString::Atoi(*Matcher.GetCaptureGroup(2));
    if (Port < 1 || Port > 65535)
    {
        OutError = TEXT("The RTSP port in StreamURL must be between 1 and 65535.");
        return false;
    }

    OutParts.Host = Matcher.GetCaptureGroup(1);
    OutParts.Port = Port;
    OutParts.AppName = Matcher.GetCaptureGroup(3);
    OutParts.StreamName = Matcher.GetCaptureGroup(4);
    return true;
}

bool FRealtimeStreamConfig::Validate(FString& OutError) const
{
    FRealtimeStreamURLParts URLParts;
    if (!ParseRealtimeStreamURL(StreamURL, URLParts, OutError))
    {
        return false;
    }
    if (Width < 2 || Height < 2 || (Width & 1) != 0 || (Height & 1) != 0)
    {
        OutError = TEXT("Width and Height must be positive even numbers (NV12 requirement).");
        return false;
    }
    if (FPS < 1 || FPS > 240 || Bitrate < 100000 || GOP < 1)
    {
        OutError = TEXT("FPS, Bitrate or GOP is outside the supported range.");
        return false;
    }
    return true;
}
