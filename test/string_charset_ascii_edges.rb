# frozen_string_literal: true

def try_op
  [:ok, yield]
rescue => e
  [:err, e.class.name, e.message]
end

# --- strip / lstrip / rstrip with charset selectors ---
puts "=== strip selectors ==="
p "  hello  ".strip(" ")
p "  hello  ".lstrip(" ")
p "  hello  ".rstrip(" ")
p "xxxyyyzzz".strip("xz")
p "xxxyyyzzz".lstrip("xy")
p "xxxyyyzzz".rstrip("yz")
p "abcdef".strip("a-z", "^cd")
p "abcdef".lstrip("a-z", "^cd")
p "abcdef".rstrip("a-z", "^cd")
p "123abc456".strip("^a-z")
p "123abc456".lstrip("^a-z")
p "123abc456".rstrip("^a-z")
p "".strip("a")
p "".lstrip("a")
p "".rstrip("a")
p "aaa".strip("a")
p "aaa".lstrip("a")
p "aaa".rstrip("a")
p "^a^".strip("^")
p "\0\0ab\0\0".strip("\0").bytes
p "\0\0ab\0\0".lstrip("\0").bytes
p "\0\0ab\0\0".rstrip("\0").bytes

# UTF-8 multi-byte edges (2-byte, 3-byte, 4-byte)
p "  café  ".strip(" ")
p "  あいう  ".lstrip(" ")
p "  あいう  ".rstrip(" ")
p "ééhelloéé".strip("é")
p "あいうXYZかきく".strip("ぁ-ん")
p "あいうXYZかきく".lstrip("ぁ-ん")
p "あいうXYZかきく".rstrip("ぁ-ん")
p "あいうえお".strip("ぁ-ん", "^う")
p "あいうえお".lstrip("ぁ-ん", "^う")
p "あいうえお".rstrip("ぁ-ん", "^う")
p "😀🎉hello🎉😀".strip("😀🎉")
p "😀🎉hello🎉😀".lstrip("😀🎉")
p "😀🎉hello🎉😀".rstrip("😀🎉")
p "😀🎉".strip("😀🎉")
p "abcあいうdef".strip("^あ-お")
p "abcあいうdef".lstrip("^あ-お")
p "abcあいうdef".rstrip("^あ-お")

# Long UTF-8 string with ASCII and multi-byte trailing/leading runs
long_u = "   " + ("あいうえお" * 200) + "   "
p long_u.lstrip(" ").bytesize
p long_u.rstrip(" ").bytesize
p long_u.strip(" ").bytesize
long_u2 = "😀😀" + ("漢字" * 200) + "🎉🎉"
p long_u2.lstrip("😀").bytesize
p long_u2.rstrip("🎉").bytesize
p long_u2.strip("😀🎉").bytesize

# Invalid UTF-8 error handling on strip/lstrip/rstrip with selectors
bad_lead = "  \xFFa  ".dup.force_encoding("UTF-8")
bad_mid = "  a\xFFb  ".dup.force_encoding("UTF-8")
bad_trail = "  a\xC3  ".dup.force_encoding("UTF-8")
p try_op { bad_lead.lstrip(" ") }
p try_op { bad_lead.rstrip(" ") }
p try_op { bad_lead.strip(" ") }
p try_op { bad_mid.lstrip(" ").bytes }
p try_op { bad_mid.rstrip(" ") }
p try_op { bad_mid.strip(" ") }
p try_op { bad_trail.lstrip(" ").bytes }
p try_op { bad_trail.rstrip(" ") }
p try_op { bad_trail.strip(" ") }

# Binary strings with strip/lstrip/rstrip selectors
bin_hi = "\x00\x80\xFFabc\xFF\x80\x00".b
r_bin = bin_hi.strip("\x00\x80\xFF".b)
p [r_bin, r_bin.encoding.name, r_bin.ascii_only?]
r_bin_l = bin_hi.lstrip("\x00\x80\xFF".b)
p [r_bin_l.bytes, r_bin_l.encoding.name, r_bin_l.ascii_only?]
r_bin_r = bin_hi.rstrip("\x00\x80\xFF".b)
p [r_bin_r.bytes, r_bin_r.encoding.name, r_bin_r.ascii_only?]
bin_a = "  abc  ".b
r_ba = bin_a.strip(" ")
p [r_ba, r_ba.encoding.name, r_ba.ascii_only?]

# --- Non-ASCII ranges in count / delete / squeeze / tr / tr_s ---
puts "=== non-ASCII ranges and transliteration ==="
jp = "あいうえおかきくけこABC123漢字日本語"
p jp.tr("ぁ-ん", "ァ-ン")
p jp.tr("ぁ-ん", "ァ-ン").tr("ァ-ン", "ぁ-ん")
p "ああいいううABC".tr_s("ぁ-ん", "ァ-ン")
p "ああいいううABC".tr_s("ぁ-ん", "☆")

# Large CJK range and cross-256 / overlapping / unsorted / >8 intervals
cjk_mix = "abc\u00FF\u0100\u0150\u3000あ漢\u9FFF\u{1F600}xyz"
p cjk_mix.count("\u3000-\u9FFF")
p cjk_mix.delete("\u3000-\u9FFF")
p "ああ漢漢\u9FFF\u9FFFxx".squeeze("\u3000-\u9FFF")
p cjk_mix.count("a-\u0150")
p cjk_mix.count("\u00FF-\u0100")
p "あいうえおかきくけこ".count("\u304B-\u3053\u3042-\u304D\u3054-\u3055")
# More than 8 separate non-ASCII intervals
many_ranges = "\u0100\u0110\u0120\u0130\u0140\u0150\u0160\u0170\u0180\u0190\u01A0\u01B0"
sample_many = "a\u0100b\u0150c\u01B0d\u01B1e"
p sample_many.count(many_ranges)
p sample_many.delete(many_ranges)

# More than 16 unsorted non-ASCII intervals (20 distinct intervals)
twenty_ranges = "\u0290\u0280\u0270\u0260\u0250\u0240\u0230\u0220\u0210\u0200\u01F0\u01E0\u01D0\u01C0\u01B0\u01A0\u0190\u0180\u0170\u0160"
sample_twenty = "x\u0160\u0161\u01F0\u0200\u0250\u0290\u0291y"
p sample_twenty.count(twenty_ranges)
p sample_twenty.delete(twenty_ranges)

# Large (>128 codepoints) non-ASCII transliteration range in tr and tr_s
wide_tr_in = "\u3000\u3042\u3080\u30FF\u3100\u3101a"
p wide_tr_in.tr("\u3000-\u3100", "A-Z")
p ("\u3000\u3000\u3080\u3080\u3100\u3100x").tr_s("\u3000-\u3100", "A-Z")
p wide_tr_in.tr("^\u3000-\u3100", "?")
p wide_tr_in.tr("\u3000-\u3100\u3042", "A-Z!")

# Maximum Unicode scalar value boundary range
max_scalar_s = "a\u{10FFFD}\u{10FFFE}\u{10FFFF}b"
p max_scalar_s.count("\u{10FFFE}-\u{10FFFF}")
p max_scalar_s.delete("\u{10FFFE}-\u{10FFFF}").codepoints
p ("\u{10FFFF}\u{10FFFE}ok\u{10FFFE}\u{10FFFF}").strip("\u{10FFFE}-\u{10FFFF}")

# Duplicate characters in tr / tr_s (Ruby 4.0 last-match-wins)
p "aba".tr("aa", "xy")
p "aba".tr("abca", "123")
p "aaa".tr_s("aa", "xy")
p "あいう".tr("ああ", "アイ")
p "あいう".tr("あいうあ", "アイウエ")
p "あいう".tr("あいうあ", "アイ")
p "ああいい".tr_s("あいうあ", "アイウエ")
p "あいうえおかきくけこ".tr("あ-こあ", "ァ-コ☆")
p "ああいいうう".tr_s("あ-こあ", "ァ-コ☆")
p "あいう".tr("あいうあ", "")

# Negated non-ASCII tr and tr_s
p "aあいうb".tr("^あいう", "X")
p "aあいうb".tr("^ぁ-ん", "☆")
p "aaあいうbb".tr_s("^ぁ-ん", "☆")
p "aあいうb".tr("^あ-こ", "")

# Multi-arg intersections (positive+positive, positive+negated, negated+negated, >4 non-ASCII args)
p jp.count("\u3000-\u30FF", "\u3040-\u309F")
p jp.count("\u3000-\u30FF", "^\u3040-\u309F")
p jp.count("^\u3040-\u309F", "^\u4E00-\u9FFF")
p jp.delete("\u3000-\u30FF", "\u3040-\u309F")
p jp.delete("\u3000-\u30FF", "^\u3040-\u309F")
p "ああいいうう".squeeze("\u3040-\u309F", "^あ")
p "あいうえおか".count("ぁ-ん", "あ-こ", "あ-お", "^い", "^え")

# Invalid reversed non-ASCII ranges
p try_op { "あ".count("ん-ぁ") }
p try_op { "あ".delete("ん-ぁ") }
p try_op { "あ".tr("ん-ぁ", "a") }

# --- ascii_only?, scrub, reverse ---
puts "=== ascii_only?, scrub, reverse ==="
a_rep = "a" * 100
a_cat = "hello" + " world"
a_dup = a_rep.dup
a_l = ("  " + a_rep).lstrip
a_r = (a_rep + "  ").rstrip
a_bs = a_rep.byteslice(10, 20)
a_sub = a_rep[10, 20]
a_j = "hi".ljust(50)
a_del = a_cat.delete(" ")
a_sq = "aaabbb".squeeze
a_tr = "abc".tr("a", "z")
a_rev = a_cat.reverse
a_sc = a_rep.scrub
p [
  "".ascii_only?,
  a_rep.ascii_only?, a_rep.ascii_only?,
  a_cat.ascii_only?, a_dup.ascii_only?,
  a_l.ascii_only?, a_r.ascii_only?,
  a_bs.ascii_only?, a_sub.ascii_only?,
  a_j.ascii_only?, a_del.ascii_only?,
  a_sq.ascii_only?, a_tr.ascii_only?,
  a_rev.ascii_only?, a_sc.ascii_only?,
  "a\0b".ascii_only?,
  "café".ascii_only?,
  "abc".b.ascii_only?,
  "\x80".b.ascii_only?
]

# scrub
u_valid = "あいうえおabc" * 20
p [u_valid.scrub == u_valid, u_valid.length, u_valid.scrub == u_valid]
p [a_rep.scrub == a_rep, a_rep.scrub.ascii_only?]
bad_utf8 = "a\xFFb\xE3\x81c\xC0\xAFd".dup.force_encoding("UTF-8")
p bad_utf8.scrub("?")
p bad_utf8.scrub("★")
p bad_utf8.scrub.bytes
bad_repl = "\xFF".dup.force_encoding("UTF-8")
p "hello".scrub(bad_repl)
p try_op { bad_utf8.scrub(bad_repl) }
p "\xFF\x00a".b.scrub("?").bytes

# reverse across lengths 0..33, long ASCII, UTF-8, binary, embedded NULs
rev_ok = true
0.upto(33) do |n|
  s = +""
  i = 0
  while i < n
    s << (65 + (i % 26)).chr
    i += 1
  end
  r = s.reverse
  exp = +""
  j = n - 1
  while j >= 0
    exp << s[j]
    j -= 1
  end
  if r != exp || !r.ascii_only?
    rev_ok = false
    puts "reverse mismatch at len #{n}: #{r.inspect} != #{exp.inspect}"
  end
end
p ["reverse_0_33", rev_ok]
long_a = "abcdefghij" * 102 + "12345"
p [long_a.reverse.reverse == long_a, long_a.reverse[0, 15], long_a.reverse.ascii_only?]
p "aéあ😀z".reverse
p "a\0bc\0d".reverse.bytes
bin_rev = "\x01\x02\x80\xFF\x00\xFE\x7F\x10\x20".b.reverse
p [bin_rev.bytes, bin_rev.encoding.name, bin_rev.ascii_only?]

# --- ljust / rjust / center & String#* ---
puts "=== justify and repeat ==="
p "hi".ljust(6)
p "hi".rjust(6)
p "hi".center(6)
p "hi".center(7)
p "hi".ljust(6, "0")
p "hi".rjust(6, "0")
p "hi".center(7, "*")
p "hi".ljust(7, "ab")
p "hi".rjust(7, "abc")
p "hi".center(9, "xy")
p "hi".ljust(5, "あ")
p "hi".rjust(5, "あい")
p "hi".center(6, "😀")
p "あいう".ljust(5, "0")
p "あいう".rjust(5, "0")
p "あいう".center(6, "☆")
p "hello".ljust(3)
p "hello".ljust(0)
p "hello".ljust(-5)
p "a".ljust(5, "\0").bytes
p try_op { "hi".ljust(5, "") }
lj_big = "x".ljust(2000)
rj_big = "x".rjust(2000, "0")
ct_big = "x".center(2001, "*")
p [lj_big.bytesize, lj_big.ascii_only?, rj_big.bytesize, rj_big.ascii_only?, ct_big.bytesize, ct_big.ascii_only?]
p ["hi".b.ljust(5, "0").encoding.name, "hi".b.ljust(5, "0").ascii_only?]
p ["hi".ljust(5, "\xFF".b).bytes, "hi".ljust(5, "\xFF".b).encoding.name]

p ["" * 5, "a" * 0, "a" * 1, "a" * 5, (" " * 1000).bytesize, (" " * 1000).ascii_only?]
p [("\0" * 5).bytes, ("\xFF".b * 4).bytes, ("\xFF".b * 4).encoding.name]
p ["abc" * 4, ("abc" * 4).ascii_only?, "あ" * 4, "😀" * 3]
p try_op { "a" * -1 }

# --- bytes & codepoints ---
puts "=== bytes and codepoints ==="
p "".bytes
p "abc\0\x7F".bytes
p "aéあ😀".bytes
p "\x00\x80\xFF".b.bytes
p ("x" * 200).bytes.length

p "".codepoints
p "abc\0".codepoints
u_cp = "aéあ😀\0z"
p u_cp.codepoints
p u_cp.length
p u_cp.codepoints
p "\x00\x80\xFF".b.codepoints
p try_op { "a\xFFb".dup.force_encoding("UTF-8").codepoints }

# --- Cross-thread mutation under Mutex before codepoints and scrub ---
puts "=== cross-thread mutation ==="
mu = Mutex.new
s_cp = +("é" * 8)
s_sc = +("é" * 8)
# Prime any per-thread length/validity metadata on the main thread first
p [s_cp.length, s_cp.codepoints.length, s_sc.valid_encoding?, s_sc.scrub == s_sc]
t = Thread.new do
  mu.synchronize do
    i = 2
    while i < 16
      s_cp.setbyte(i, 97)
      i += 1
    end
    s_sc.setbyte(0, 0xFF)
  end
end
t.join
mu.synchronize do
  cps_after = s_cp.codepoints
  p [cps_after.length, cps_after[0], cps_after[1], cps_after[14]]
  p s_sc.scrub("?").codepoints
end
