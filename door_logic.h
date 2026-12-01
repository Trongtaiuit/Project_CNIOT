// door_logic.h — Logic thuần C++ (không phụ thuộc Arduino) để dùng chung
// cho firmware ESP32 và chương trình kiểm thử trên máy tính.
//   1) Debouncer       : chống dội / lọc nhiễu cho từng cảm biến
//   2) DirectionCounter: máy trạng thái xác định chiều VÀO/RA trên 2 cảm biến
//   3) HourProfile     : hồ sơ lưu lượng theo giờ (Welford) + z-score
//   4) ScenarioRunner  : 40 lượt thử theo kịch bản (tự kiểm tra độ chính xác)
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>

// ---------------------------------------------------------------------------
// 1) Debouncer: trạng thái chỉ đổi khi giá trị thô khác trạng thái hiện tại
//    liên tiếp N mẫu. Với chu kỳ 25 ms và N = 3 → lọc mọi xung nhiễu < 75 ms.
// ---------------------------------------------------------------------------
struct Debouncer {
  bool state = false;
  uint8_t cnt = 0;
  uint8_t need = 3;
  explicit Debouncer(uint8_t n = 3) : need(n) {}
  bool update(bool raw) {
    if (raw != state) {
      if (++cnt >= need) { state = raw; cnt = 0; }
    } else {
      cnt = 0;
    }
    return state;
  }
  void reset() { state = false; cnt = 0; }
};

// ---------------------------------------------------------------------------
// 2) DirectionCounter
//   Cảm biến A đặt phía NGOÀI, B đặt phía TRONG. Mã trạng thái s = (A<<1)|B:
//     0 = 00 (trống)   2 = 10 (chỉ A)   3 = 11 (cả hai)   1 = 01 (chỉ B)
//   Một "chuỗi" bắt đầu khi rời 00 và kết thúc khi quay về 00.
//   Trong chuỗi đếm:
//     kin  = số lần 11 → 01 (A nhả trước B: có người dịch từ ngoài vào trong)
//     kout = số lần 11 → 10 (B nhả trước A: có người dịch từ trong ra ngoài)
//   Kết thúc chuỗi:
//     - lead = A, thoát qua B  →  vào = max(1, kin)
//       (kout ở đây chỉ là người trước rời B / lùi khỏi B, không đổi số người vào)
//     - lead = A, thoát qua A  →  vào = max(0, kin - kout)   (quay lui → 0)
//     - lead = B: đối xứng cho chiều RA.
//   Hai người đi sát nhau: người 2 chạm A khi người 1 còn ở B → chuỗi
//   10,11,01,11,01,00 → kin = 2 → đếm 2 người trong cùng một chuỗi.
// ---------------------------------------------------------------------------
enum : uint8_t { LEAD_NONE = 0, LEAD_A = 1, LEAD_B = 2 };

struct PassResult {
  int8_t in = 0;
  int8_t out = 0;
  uint32_t tStart = 0;   // ms: lúc cảm biến đầu tiên kích hoạt
  uint32_t tEnd = 0;     // ms: lúc nhận diện xong
  bool noise = false;    // chuỗi quá ngắn → coi là nhiễu, bỏ qua
};

class DirectionCounter {
 public:
  uint32_t minPassMs = 120;     // chuỗi ngắn hơn → nhiễu
  uint32_t blockedMs = 8000;    // bị che quá lâu → báo "cảm biến bị chặn"

  // Trả về true khi một chuỗi kết thúc (r được điền).
  bool update(bool a, bool b, uint32_t now, PassResult& r) {
    uint8_t s = (a ? 2 : 0) | (b ? 1 : 0);
    if (!active_) {
      if (s != 0) {
        active_ = true; t0_ = now; kin_ = kout_ = 0; blockedFlag_ = false;
        lead_ = (s == 2) ? LEAD_A : (s == 1) ? LEAD_B : LEAD_NONE;
        last_ = s; prev_ = s;
      }
      return false;
    }
    if (s != prev_) {
      if (prev_ == 3 && s == 1) { kin_++;  if (lead_ == LEAD_NONE) lead_ = LEAD_A; }
      if (prev_ == 3 && s == 2) { kout_++; if (lead_ == LEAD_NONE) lead_ = LEAD_B; }
      if (s != 0) last_ = s;
      prev_ = s;
      if (s == 0) {                       // chuỗi kết thúc
        active_ = false;
        r = PassResult();
        r.tStart = t0_; r.tEnd = now;
        if (now - t0_ < minPassMs) { r.noise = true; return true; }
        if (lead_ == LEAD_A) {
          bool through = (last_ == 1) || (last_ == 3);
          int back = kin_ - kout_;
          r.in = (int8_t)(through ? (kin_ > 1 ? kin_ : 1) : (back > 0 ? back : 0));
        } else if (lead_ == LEAD_B) {
          bool through = (last_ == 2) || (last_ == 3);
          int back = kout_ - kin_;
          r.out = (int8_t)(through ? (kout_ > 1 ? kout_ : 1) : (back > 0 ? back : 0));
        }
        if (r.in == 0 && r.out == 0) r.noise = true;   // quay lui / nhiễu
        return true;
      }
    }
    return false;
  }
  // true đúng một lần khi bị che lâu hơn blockedMs
  bool checkBlocked(uint32_t now) {
    if (active_ && !blockedFlag_ && now - t0_ > blockedMs) { blockedFlag_ = true; return true; }
    return false;
  }
  bool active() const { return active_; }
  uint8_t lead() const { return lead_; }
  uint32_t startedAt() const { return t0_; }
  void reset() { active_ = false; prev_ = 0; }

 private:
  bool active_ = false, blockedFlag_ = false;
  uint8_t prev_ = 0, last_ = 0, lead_ = LEAD_NONE;
  int kin_ = 0, kout_ = 0;
  uint32_t t0_ = 0;
};

// ---------------------------------------------------------------------------
// 3) HourProfile — hồ sơ lưu lượng bình thường theo từng giờ (0..23)
//    x = số lượt VÀO trong giờ đó. Cập nhật online bằng Welford:
//      n += 1; d = x - mean; mean += d/n; m2 += d*(x - mean); sd = sqrt(m2/(n-1))
//    n bị chặn ở N_CAP → các ngày gần đây có trọng số lớn hơn (thích nghi dần).
//    z = (x - mean) / max(sd, SIGMA_FLOOR)
//    SIGMA_FLOOR tránh chia cho 0 ở giờ khuya (mean≈0, sd≈0): 1 người lúc
//    nửa đêm với mean=0.05 → z = (1-0.05)/0.25 = 3.8 → bất thường.
// ---------------------------------------------------------------------------
struct HourStat { float mean; float m2; uint16_t n; };

struct HourProfile {
  static constexpr float SIGMA_FLOOR = 0.25f;
  static constexpr uint16_t N_CAP = 60;
  HourStat h[24];
  bool seeded = false;

  float sd(int i) const { return h[i].n > 1 ? sqrtf(h[i].m2 / (h[i].n - 1)) : 0.0f; }
  float sdEff(int i) const { float s = sd(i); return s > SIGMA_FLOOR ? s : SIGMA_FLOOR; }
  float z(int i, float x) const { return (x - h[i].mean) / sdEff(i); }

  void add(int i, float x) {
    HourStat& s = h[i];
    if (s.n < N_CAP) {
      s.n++;
      float d = x - s.mean;
      s.mean += d / s.n;
      s.m2 += d * (x - s.mean);
    } else {                       // cửa sổ trượt xấp xỉ: giữ n = N_CAP
      float var = s.m2 / (s.n - 1);
      float d = x - s.mean;
      s.mean += d / s.n;
      var += (d * (x - s.mean) - var) / s.n;
      s.m2 = var * (s.n - 1);
    }
  }

  // Hồ sơ "tiên nghiệm" cho phòng lab (tương đương 14 ngày ảo) để hệ thống
  // chạy được ngay trong Wokwi. Dữ liệu thật sẽ dần thay thế (Welford).
  void seedDefault() {
    static const float m[24] = {0.05f,0.05f,0.05f,0.05f,0.05f,0.05f, 0.5f, 3, 10, 8, 7, 9,
                                12, 10, 8, 8, 9, 11, 5, 3, 2, 1, 0.3f, 0.1f};
    const uint16_t n = 14;
    for (int i = 0; i < 24; i++) {
      float sdv = m[i] < 0.2f ? 0.2f : 0.3f * m[i] + 0.3f;
      h[i].mean = m[i]; h[i].n = n; h[i].m2 = sdv * sdv * (n - 1);
    }
    seeded = true;
  }
  void clear() { memset(h, 0, sizeof(h)); seeded = false; }
};

// ---------------------------------------------------------------------------
// 4) ScenarioRunner — 40 lượt thử theo kịch bản, sinh tín hiệu thô của 2 cảm
//    biến theo chu kỳ 25 ms, có chèn nhiễu ngẫu nhiên (xung 1 mẫu), rồi đưa qua
//    ĐÚNG Debouncer + DirectionCounter mà thiết bị dùng thật.
//    Kịch bản (tổng 40):
//      14 × 1 người vào        12 × 1 người ra
//       4 × 2 người vào sát      2 × 2 người ra sát
//       4 × vào rồi quay lui (kỳ vọng 0)
//       4 × vào ngập ngừng (A,AB,A,AB,B) (kỳ vọng 1 vào)
// ---------------------------------------------------------------------------
struct XorShift {
  uint32_t s;
  explicit XorShift(uint32_t seed) : s(seed ? seed : 1) {}
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  uint32_t range(uint32_t lo, uint32_t hi) { return lo + next() % (hi - lo + 1); }
  float uni() { return (next() & 0xFFFFFF) / 16777216.0f; }
};

enum ScenType : uint8_t { SC_IN = 0, SC_OUT, SC_IN2, SC_OUT2, SC_ABORT, SC_HESIT, SC_COUNT };
static const char* const SCEN_NAME[SC_COUNT] = {"1 vao", "1 ra", "2 vao sat", "2 ra sat", "quay lui", "ngap ngung"};

struct ScenarioReport {
  int trials = 0, correct = 0;
  int countedIn = 0, countedOut = 0, expectIn = 0, expectOut = 0;
  int falseCounts = 0;           // lượt bị đếm thừa
  int missed = 0;                // lượt bị đếm thiếu
  int perTypeTotal[SC_COUNT] = {0};
  int perTypeOk[SC_COUNT] = {0};
  float accuracy() const { return trials ? 100.0f * correct / trials : 0; }
};

class ScenarioRunner {
 public:
  static constexpr uint32_t TICK = 25;     // ms
  float glitchProb = 0.03f;                // xác suất lật 1 mẫu / cảm biến / tick

  ScenarioReport run(uint32_t seed, uint8_t debounceN = 3) {
    XorShift rng(seed);
    ScenarioReport rep;
    uint8_t plan[40]; int k = 0;
    auto put = [&](uint8_t t, int c) { for (int i = 0; i < c; i++) plan[k++] = t; };
    put(SC_IN, 14); put(SC_OUT, 12); put(SC_IN2, 4); put(SC_OUT2, 2); put(SC_ABORT, 4); put(SC_HESIT, 4);
    for (int i = 39; i > 0; i--) { int j = rng.next() % (i + 1); uint8_t t = plan[i]; plan[i] = plan[j]; plan[j] = t; }

    for (int i = 0; i < 40; i++) {
      Debouncer da(debounceN), db(debounceN);
      DirectionCounter dc;
      Seg seg[16]; int ns = build((ScenType)plan[i], rng, seg);
      int expIn = 0, expOut = 0;
      switch (plan[i]) {
        case SC_IN: expIn = 1; break;  case SC_OUT: expOut = 1; break;
        case SC_IN2: expIn = 2; break; case SC_OUT2: expOut = 2; break;
        case SC_HESIT: expIn = 1; break; default: break;
      }
      uint32_t end = 0; for (int s = 0; s < ns; s++) if (seg[s].t1 > end) end = seg[s].t1;
      end += 600;
      int gotIn = 0, gotOut = 0;
      for (uint32_t t = 0; t <= end; t += TICK) {
        bool a = false, b = false;
        for (int s = 0; s < ns; s++) if (t >= seg[s].t0 && t < seg[s].t1) { if (seg[s].sensor == 0) a = true; else b = true; }
        if (rng.uni() < glitchProb) a = !a;
        if (rng.uni() < glitchProb) b = !b;
        PassResult r;
        if (dc.update(da.update(a), db.update(b), 1000 + t, r)) { gotIn += r.in; gotOut += r.out; }
      }
      rep.trials++; rep.perTypeTotal[plan[i]]++;
      rep.expectIn += expIn; rep.expectOut += expOut; rep.countedIn += gotIn; rep.countedOut += gotOut;
      int diff = (gotIn + gotOut) - (expIn + expOut);
      if (gotIn == expIn && gotOut == expOut) { rep.correct++; rep.perTypeOk[plan[i]]++; }
      else if (diff > 0) rep.falseCounts++;
      else rep.missed++;
    }
    return rep;
  }

 private:
  struct Seg { uint8_t sensor; uint32_t t0, t1; };   // sensor 0 = A, 1 = B
  // Một người đi từ cảm biến X sang Y: X bật lúc t, Y bật sau d1, X tắt sau d2, Y tắt sau d3
  static int person(Seg* s, uint8_t first, uint32_t t, XorShift& r, uint32_t* xOff) {
    uint32_t d1 = r.range(120, 450), d2 = r.range(150, 500), d3 = r.range(120, 450);
    uint8_t second = first ^ 1;
    s[0] = {first, t, t + d1 + d2};
    s[1] = {second, t + d1, t + d1 + d2 + d3};
    if (xOff) *xOff = t + d1 + d2;       // thời điểm cảm biến đầu nhả
    return 2;
  }
  int build(ScenType ty, XorShift& r, Seg* s) {
    uint32_t t0 = 500; uint32_t off;
    switch (ty) {
      case SC_IN:  return person(s, 0, t0, r, nullptr);
      case SC_OUT: return person(s, 1, t0, r, nullptr);
      case SC_IN2:
      case SC_OUT2: {
        uint8_t f = (ty == SC_IN2) ? 0 : 1;
        int n = person(s, f, t0, r, &off);
        uint32_t gap = r.range(125, 300);  // khe hở giữa 2 người tại cảm biến đầu
        n += person(s + n, f, off + gap, r, nullptr);
        return n;
      }
      case SC_ABORT: {                      // chạm A (có thể chạm cả B) rồi lùi ra
        uint32_t d = r.range(200, 600);
        s[0] = {0, t0, t0 + d + 400};
        if (r.next() & 1) { s[1] = {1, t0 + d, t0 + d + 250}; return 2; }
        return 1;
      }
      case SC_HESIT: {                      // A, AB, A, AB, B, trống
        uint32_t a1 = t0, b1 = t0 + r.range(150, 300), b1e = b1 + r.range(150, 300);
        uint32_t b2 = b1e + r.range(150, 300), ae = b2 + r.range(150, 300), b2e = ae + r.range(150, 400);
        s[0] = {0, a1, ae}; s[1] = {1, b1, b1e}; s[2] = {1, b2, b2e};
        return 3;
      }
      default: return 0;
    }
  }
};
