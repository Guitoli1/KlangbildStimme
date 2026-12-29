#include "RoomEar.h"
#include "RoomTrees.h"

namespace room
{
void judge (Heard& h)
{
    h.settings = {};
    h.settings.echoMix = 0; h.settings.hallMix = 0;
    if (! h.ok) return;
    std::array<float, numEchoTraits + numHallTraits> t {};
    std::copy (h.echo.begin(), h.echo.end(), t.begin());
    std::copy (h.hall.begin(), h.hall.end(), t.begin() + numEchoTraits);

    // Tiefe Töne hinterlassen bei kurzen Zeiten auch Spitzen, dort muss das Echo deutlicher sein
    // (so gewählt, dass bei 100 Aufnahmen ohne Echo höchstens fünf falsche Treffer übrig bleiben)
    const float limit = h.echoMs < 95.0f ? 36.0f : h.echoMs < 130.0f ? 27.0f : 17.5f;
    if (h.echo[0] > limit)
    {
        h.settings.echoMs = h.echoMs;
        h.settings.echoMix = juce::jlimit (4.0f, 70.0f, lupe::askForest (echoMixTrees, t.data()) + echoMixBase);
        h.settings.echoRepeat = juce::jlimit (0.0f, 8.0f, lupe::askForest (echoRepeatTrees, t.data()) + echoRepeatBase);
    }
    const float wet = lupe::askForest (hallMixTrees, t.data()) + hallMixBase;
    h.settings.hallSeconds = juce::jlimit (0.4f, 6.0f, std::exp (lupe::askForest (hallTimeTrees, t.data()) + hallTimeBase));
    h.settings.hallMix = wet > hallLimit ? juce::jmin (70.0f, hallScale * (wet - hallLimit) + hallLimit + hallOffset) : 0.0f;
}
} // namespace room
