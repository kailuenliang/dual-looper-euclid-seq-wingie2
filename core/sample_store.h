// sample_store.h — a circular audio memory with selectable quality.
//
// Positions are absolute storage-sample counts since the last reset (uint32),
// so "the sample written 3 s ago" is just written() - 3 * rate.  Reads of
// positions that were never written, or were already overwritten, return 0.
// Writing is sequential only (one write head), which is what a delay needs and
// what lets 4-bit ADPCM work: it is encoded in independent 64-sample blocks.
#pragma once
#include "w2_core.h"

namespace w2 {

enum Quality : uint8_t { Q_22K_8BIT = 0, Q_11K_8BIT, Q_8K_8BIT, Q_22K_4BIT, Q_11K_4BIT, Q_COUNT };

struct QualityInfo { uint8_t decimation; bool adpcm; const char *label; };
inline const QualityInfo &qualityInfo(int q) {
  static const QualityInfo t[Q_COUNT] = {
    {2, false, "22 kHz 8-bit"},
    {4, false, "11 kHz 8-bit"},
    {5, false, "8.8 kHz 8-bit"},
    {2, true, "22 kHz 4-bit ADPCM"},
    {4, true, "11 kHz 4-bit ADPCM"},
  };
  return t[q < 0 || q >= Q_COUNT ? 0 : q];
}

// ------------------------------------------------------------------ codecs
struct MuLawTable {
  float decode[256];
  MuLawTable() {
    for (int i = 0; i < 256; i++) {
      int u = ~i & 0xff, sign = u & 0x80, e = (u >> 4) & 7, m = u & 0x0f;
      int mag = (((m << 3) + 0x84) << e) - 0x84;
      decode[i] = (sign ? -mag : mag) / 32768.f;
    }
  }
  static uint8_t encode(float x) {
    int s = (int)(clampf(x, -1.f, 1.f) * 32767.f), sign = 0;
    if (s < 0) { s = -s; sign = 0x80; }
    s += 0x84;
    if (s > 32635 + 0x84) s = 32635 + 0x84;
    int e = 7;
    for (int mask = 0x4000; (s & mask) == 0 && e > 0; mask >>= 1) e--;
    return (uint8_t) ~(sign | (e << 4) | ((s >> (e + 3)) & 0x0f));
  }
};

namespace adpcm {
static const int kBlock = 64;                 // samples per block
static const int kBlockBytes = 4 + kBlock / 2; // int16 predictor, uint8 index, pad, nibbles
inline int step(int i) {
  static const int16_t t[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60,
    66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598,
    658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026,
    4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767};
  return t[i];
}
inline int indexAdjust(int code) { static const int8_t t[8] = {-1, -1, -1, -1, 2, 4, 6, 8}; return t[code & 7]; }
struct State { int pred = 0, index = 0; };
inline int decodeNibble(State &s, int code) {
  int st = step(s.index), diff = st >> 3;
  if (code & 4) diff += st;
  if (code & 2) diff += st >> 1;
  if (code & 1) diff += st >> 2;
  s.pred += (code & 8) ? -diff : diff;
  if (s.pred > 32767) s.pred = 32767; else if (s.pred < -32768) s.pred = -32768;
  s.index += indexAdjust(code);
  if (s.index < 0) s.index = 0; else if (s.index > 88) s.index = 88;
  return s.pred;
}
inline int encodeSample(State &s, int x) {
  int st = step(s.index), diff = x - s.pred, code = 0;
  if (diff < 0) { code = 8; diff = -diff; }
  if (diff >= st) { code |= 4; diff -= st; }
  if (diff >= st >> 1) { code |= 2; diff -= st >> 1; }
  if (diff >= st >> 2) { code |= 1; }
  decodeNibble(s, code);   // keep the encoder in step with the decoder
  return code;
}
}  // namespace adpcm

// ------------------------------------------------------------------ the store
struct ReadCache {          // one per read head (ADPCM decodes a whole block at a time)
  uint32_t block = 0xffffffff, gen = 0;
  int16_t s[adpcm::kBlock];
};

class SampleStore {
 public:
  static const int kMaxChunks = 256;

  void setChunks(uint8_t **chunks, int n) { for (int i = 0; i < n && i < kMaxChunks; i++) chunk_[i] = chunks[i]; n_ = n; }
  void configure(int quality, const MuLawTable *mu) {
    q_ = qualityInfo(quality); mu_ = mu;
    if (q_.adpcm) {
      blocksPerChunk_ = kChunkBytes / adpcm::kBlockBytes;
      capacity_ = (uint32_t)n_ * blocksPerChunk_ * adpcm::kBlock;
    } else {
      capacity_ = (uint32_t)n_ * kChunkBytes;
    }
    reset();
  }
  void reset() { wDirty_ = false; written_ = 0; floor_ = 0; pendingN_ = 0; enc_ = adpcm::State(); blockStart_ = enc_; gen_++; }
  // Forget everything recorded so far: older positions read as silence from now on.
  // Positions stay continuous, so a Hold loop keeps its place on the grid.
  void erase() {
    floor_ = written_;
    for (int i = 0; i < pendingN_; i++) pending_[i] = 0;
  }

  uint32_t capacity() const { return capacity_; }     // storage samples
  // The chunks behind the store (Recursive Feedback borrows them for its delay).
  int chunkCount() const { return n_; }
  uint8_t *chunkAt(int i) const { return chunk_[i]; }
  int chunkOf(uint32_t pos) const { return capacity_ ? (int)((pos % capacity_) / (capacity_ / (uint32_t)n_)) : 0; }

  uint32_t written() const { return written_; }       // absolute write position
  // how many of the newest samples can still be read back (not overwritten, not erased)
  uint32_t readable() const {
    uint32_t n = written_ - floor_;
    uint32_t cap = capacity_ > 256 ? capacity_ - 256 : 0;
    return n < cap ? n : cap;
  }
  // In-place overdub (tape-loop style): random-access writes into what was recorded.
  // 8-bit: one byte per sample.  4-bit ADPCM: the block being edited is kept decoded and
  // re-encoded (from its own header state) when the head moves to another block.
  bool canOverwrite() const { return capacity_ > 0; }
  void overwrite(uint32_t pos, float v) {
    if (!capacity_) return;
    int32_t age = (int32_t)(written_ - pos);
    if (age <= 0 || (uint32_t)age > capacity_ || (uint32_t)age > written_) return;
    if (!q_.adpcm) {
      uint32_t i = pos % capacity_;
      chunk_[i / kChunkBytes][i % kChunkBytes] = MuLawTable::encode(v);
      return;
    }
    const int16_t x = (int16_t)(clampf(v, -1.f, 1.f) * 32767.f);
    if ((uint32_t)age <= (uint32_t)pendingN_) { pending_[pos - (written_ - pendingN_)] = x; return; }   // not encoded yet
    uint32_t b = pos / adpcm::kBlock;
    if (!wDirty_ || wBlock_ != b) {
      flushWrites();
      ReadCache c; decodeBlock(b, c);
      __builtin_memcpy(wBuf_, c.s, sizeof(wBuf_));
      wBlock_ = b; wDirty_ = true;
    }
    wBuf_[pos % adpcm::kBlock] = x;
  }
  // Write back the ADPCM block being edited (call when the overdub head stops).
  void flushWrites() {
    if (!wDirty_) return;
    wDirty_ = false;
    // only if that block is still in memory (not overwritten by new recording)
    int32_t ageBlocks = (int32_t)(written_ / adpcm::kBlock - wBlock_);
    if (ageBlocks <= 0 || (uint32_t)ageBlocks * adpcm::kBlock > capacity_) return;
    uint8_t *p = blockPtr(wBlock_);
    adpcm::State st; int16_t pred; __builtin_memcpy(&pred, p, 2); st.pred = pred; st.index = p[2] > 88 ? 88 : p[2];
    for (int i = 0; i < adpcm::kBlock; i += 2) {
      int lo = adpcm::encodeSample(st, wBuf_[i]), hi = adpcm::encodeSample(st, wBuf_[i + 1]);
      p[4 + i / 2] = (uint8_t)(lo | (hi << 4));
    }
    gen_++;   // readers decode the block again
  }
  // Make positions from `pos` on readable again (as silence) after an erase, so an
  // in-place overdub loop can record into them.
  void lowerFloor(uint32_t pos) {
    if ((int32_t)(floor_ - pos) <= 0) return;
    silence(pos, floor_);
    floor_ = pos;
  }
  // Fill [from, to) with silence (fast, chunk by chunk / block by block).
  void silence(uint32_t from, uint32_t to) {
    if (!capacity_) return;
    uint32_t n = to - from;
    if (n > capacity_) { from = to - capacity_; n = capacity_; }
    if (!q_.adpcm) {
      const uint8_t z = MuLawTable::encode(0.f);
      while (n) {
        uint32_t i = from % capacity_, off = i % kChunkBytes, k = kChunkBytes - off;
        if (k > n) k = n;
        __builtin_memset(chunk_[i / kChunkBytes] + off, z, k);
        from += k; n -= k;
      }
      return;
    }
    flushWrites();
    while (n && from % adpcm::kBlock) { overwrite(from, 0.f); from++; n--; }
    while (n >= (uint32_t)adpcm::kBlock) {
      uint32_t b = from / adpcm::kBlock;
      int32_t ageBlocks = (int32_t)(written_ / adpcm::kBlock - b);
      if (ageBlocks > 0 && (uint32_t)ageBlocks * adpcm::kBlock <= capacity_) __builtin_memset(blockPtr(b), 0, adpcm::kBlockBytes);
      else for (int i = 0; i < adpcm::kBlock; i++) overwrite(from + i, 0.f);   // the pending block
      from += adpcm::kBlock; n -= adpcm::kBlock;
    }
    while (n) { overwrite(from, 0.f); from++; n--; }
    flushWrites();
    gen_++;
  }
  int decimation() const { return q_.decimation; }
  float rate() const { return (float)kSampleRate / q_.decimation; }

  void write(float v) {
    if (!capacity_) return;
    if (wDirty_) flushWrites();
    if (!q_.adpcm) {
      uint32_t i = written_ % capacity_;
      chunk_[i / kChunkBytes][i % kChunkBytes] = MuLawTable::encode(v);
    } else {
      pending_[pendingN_++] = (int16_t)(clampf(v, -1.f, 1.f) * 32767.f);
      if (pendingN_ == adpcm::kBlock) { encodeBlock(written_ / adpcm::kBlock); pendingN_ = 0; blockStart_ = enc_; }
    }
    written_++;
  }

  float read(uint32_t pos, ReadCache &c) const {
    if ((int32_t)(pos - floor_) < 0) return 0.f;   // erased
    int32_t age = (int32_t)(written_ - pos);   // 1 = the newest sample
    if (q_.adpcm && age <= 0) {
      // the block still being filled lives in pending_
      uint32_t off = pos - (written_ - pendingN_);
      return off < (uint32_t)pendingN_ ? pending_[off] * (1.f / 32768.f) : 0.f;
    }
    if (age <= 0 || (uint32_t)age > written_ || (uint32_t)age > capacity_) return 0.f;
    if (!q_.adpcm) {
      uint32_t i = pos % capacity_;
      return mu_->decode[chunk_[i / kChunkBytes][i % kChunkBytes]];
    }
    uint32_t b = pos / adpcm::kBlock;
    if ((int32_t)(written_ / adpcm::kBlock - b) <= 0) {   // inside the pending block
      uint32_t off = pos - (written_ - pendingN_);
      return off < (uint32_t)pendingN_ ? pending_[off] * (1.f / 32768.f) : 0.f;
    }
    if (wDirty_ && b == wBlock_) return wBuf_[pos % adpcm::kBlock] * (1.f / 32768.f);   // being overdubbed
    if (c.block != b || c.gen != gen_) decodeBlock(b, c);
    return c.s[pos % adpcm::kBlock] * (1.f / 32768.f);
  }

 private:
  uint8_t *blockPtr(uint32_t absBlock) const {
    uint32_t nb = capacity_ / adpcm::kBlock, r = absBlock % nb;
    return chunk_[r / blocksPerChunk_] + (r % blocksPerChunk_) * adpcm::kBlockBytes;
  }
  void encodeBlock(uint32_t absBlock) {
    uint8_t *p = blockPtr(absBlock);
    adpcm::State s = blockStart_;
    int16_t pred = (int16_t)s.pred;
    __builtin_memcpy(p, &pred, 2); p[2] = (uint8_t)s.index; p[3] = 0;
    for (int i = 0; i < adpcm::kBlock; i += 2) {
      int lo = adpcm::encodeSample(s, pending_[i]), hi = adpcm::encodeSample(s, pending_[i + 1]);
      p[4 + i / 2] = (uint8_t)(lo | (hi << 4));
    }
    enc_ = s;
  }
  void decodeBlock(uint32_t absBlock, ReadCache &c) const {
    const uint8_t *p = blockPtr(absBlock);
    adpcm::State s; int16_t pred; __builtin_memcpy(&pred, p, 2); s.pred = pred; s.index = p[2] > 88 ? 88 : p[2];
    for (int i = 0; i < adpcm::kBlock; i += 2) {
      c.s[i] = (int16_t)adpcm::decodeNibble(s, p[4 + i / 2] & 15);
      c.s[i + 1] = (int16_t)adpcm::decodeNibble(s, p[4 + i / 2] >> 4);
    }
    c.block = absBlock; c.gen = gen_;
  }

  uint8_t *chunk_[kMaxChunks];
  int n_ = 0, blocksPerChunk_ = 1;
  QualityInfo q_ = {2, false, ""};
  const MuLawTable *mu_ = nullptr;
  uint32_t capacity_ = 0, written_ = 0, gen_ = 0, floor_ = 0;
  int16_t pending_[adpcm::kBlock];
  int16_t wBuf_[adpcm::kBlock];
  uint32_t wBlock_ = 0; bool wDirty_ = false;
  int pendingN_ = 0;
  adpcm::State enc_, blockStart_;
};

}  // namespace w2
