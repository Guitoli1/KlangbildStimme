#pragma once

// Kleine Entscheidungsbäume: drei Ja-Nein-Fragen je Baum, die Antworten vieler Bäume werden zusammengezählt
namespace lupe
{
struct Tree { unsigned char ask[7]; float limit[7]; float leaf[8]; };
template <typename Trees>
inline float askForest (const Trees& trees, const float* traits)
{
    float r = 0;
    for (auto& b : trees)
    {
        int k = 0;
        for (int d = 0; d < 3; ++d) k = 2 * k + (traits[b.ask[k]] <= b.limit[k] ? 1 : 2);
        r += b.leaf[k - 7];
    }
    return r;
}
} // namespace lupe
