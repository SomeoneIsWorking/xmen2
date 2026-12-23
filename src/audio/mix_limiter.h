#ifndef X2_MIX_LIMITER_H
#define X2_MIX_LIMITER_H

namespace x2::audio {

/* Keeps the sum of every playing sound within full scale by turning the whole
   mix down while it is too loud, instead of cutting the peaks off, which is
   heard as crackle. A mix within full scale passes unchanged. */
class MixLimiter {
public:
  /* `mix` is `frames` stereo pairs at `rate`; both sides get one gain, so a
     loud sound does not move the picture between the speakers. */
  void apply(float *mix, int frames, int rate);

private:
  /* What is taken off, 0 to 1: a gain near 1 has no room for small steps. */
  float m_cut = 0.0F;
  int m_held = 0;
};

} // namespace x2::audio

#endif
