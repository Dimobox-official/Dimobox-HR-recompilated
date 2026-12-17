// Parallelize independent synthesis rows. Every lane still accumulates
// subbands from 0 to 31 with separate multiply and add rounding.
namespace {
struct SynthesisRows {
    using Four = float __attribute__((vector_size(16)));
    Four weights[4][32][4];

    explicit SynthesisRows(const Tables& t) {
        for (int a = 0; a < 64; ++a)
            for (int m = 0; m < 32; ++m)
                weights[a / 16][m][a % 16 / 4][a % 4] = t.N[a][m];
    }

    void apply(const float* samples, float* out) const {
        for (const auto& block : weights) {
            Four x{}, y{}, z{}, w{};
            for (int m = 0; m < 32; ++m) {
                const float sample = samples[m];
                x += block[m][0] * sample;
                y += block[m][1] * sample;
                z += block[m][2] * sample;
                w += block[m][3] * sample;
            }
            // Store without assuming extra alignment or a vector alias.
            std::memcpy(out, &x, sizeof x);
            std::memcpy(out + 4, &y, sizeof y);
            std::memcpy(out + 8, &z, sizeof z);
            std::memcpy(out + 12, &w, sizeof w);
            out += 16;
        }
    }
};
}
