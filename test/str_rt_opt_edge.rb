# Edge cases for String runtime optimizations: equality, reverse search,
# charset transforms, case mapping, slicing, gsub, scrub, codepoints,
# chars, and reverse across ASCII, multibyte UTF-8, binary, embedded NULs,
# and invalid UTF-8 strings.

def try
  yield
rescue => e
  [e.class.name, e.message]
end

# 1. String equality (== and Hash lookup)
a1 = "hello" + " world"
a2 = "hello " + "world"
puts "eq_ascii: #{a1 == a2} #{a1 == "hello world"} #{a1 == "hello worlX"} #{a1 == "hello"}"
n1 = "a\0b"
n2 = "a" + "\0" + "b"
n3 = "a\0c"
puts "eq_nul: #{n1 == n2} #{n1 == "a"} #{n1 == n3} #{"\0" == ""} #{"\0" == "\0\0"}"
puts "eq_bin: #{"abc".b == "abc"} #{"".b == ""} #{"a\0b".b == "a\0b"} #{"\xFF".b == "\xFF"} #{"\xFF".b == "\xFF".b}"
puts "eq_utf8_bin: #{"caf\xC3\xA9".b == "caf\u00E9"} #{"caf\u00E9" == "caf\xC3\xA9".b}"
puts "eq_1char: #{"ab"[0] == "a"} #{"ab"[1] == "b"} #{"ab"[0] == "a".b}"
h = { n1 => 1, "abc" => 2, "\xFF".b => 3, "\xFF" => 4 }
puts "eq_hash: #{h[n2]} #{h["a"]} #{h["abc".b]} #{h["\xFF".b]} #{h["\xFF"]}"

# 2. Reverse search (rindex, byterindex, rpartition)
hay1 = "0123456789abcdef0123456789abcdef"
puts "rindex_1b: #{hay1.rindex("0")} #{hay1.rindex("f")} #{hay1.rindex("z").inspect} #{"abcdefg".rindex("a")} #{"abcdefgh".rindex("a")}"
puts "rindex_mb: #{hay1.rindex("0123")} #{hay1.rindex("cdef")} #{hay1.rindex("012X").inspect} #{"ab".rindex("abc").inspect} #{"abc".rindex("")}"
hay2 = "axb" + ("c" * 20) + "axc" + "axb" + "dd"
puts "rindex_prefilter: #{hay2.rindex("axb")} #{hay2.rindex("axc")} #{hay2.rindex("axb", 10)}"
hay_nul = "ab\0cd\0ab\0ef"
puts "rindex_nul: #{hay_nul.rindex("ab\0")} #{hay_nul.byterindex("ab\0")} #{hay_nul.rindex("\0")} #{hay_nul.rpartition("ab\0").inspect}"
hay_u = "あいうabあいうcd"
puts "rindex_utf8: #{hay_u.rindex("あいう")} #{hay_u.byterindex("あいう")} #{hay_u.rindex("あいう", 4)} #{hay_u.rpartition("あいう").inspect}"
puts "rpart_miss: #{"abc".rpartition("xyz").inspect} #{"abc".rpartition("").inspect}"

# 3. Invalid UTF-8 after .length (must never misclassify as 7-bit ASCII)
inv1 = "abc\xFFdef"
inv2 = "a\xC0\xAFb"
inv3 = "\xED\xA0\x80"
inv4 = "\u00E9\xFF\x80z"
puts "inv_len: #{inv1.length} #{inv2.length} #{inv3.length} #{inv4.length}"
puts "inv_case_err: #{try { inv1.upcase }[0]} #{try { inv2.downcase }[0]} #{try { inv3.swapcase }[0]} #{try { inv1.capitalize }[0]} #{try { inv2.downcase(:fold) }[0]}"
puts "inv_case_ascii: #{inv1.upcase(:ascii).bytes.inspect} #{inv2.upcase(:ascii).bytes.inspect}"
puts "inv_rev: #{inv1.reverse.bytes.inspect} #{inv4.reverse.bytes.inspect}"
puts "inv_slice: #{inv4[0, 1].bytes.inspect} #{inv4[1, 1].bytes.inspect} #{inv4[2, 1].bytes.inspect} #{inv4[1, 2].bytes.inspect} #{inv4[1, 3].bytes.inspect}"
puts "inv_strip: #{try { "  \xFFa".lstrip(" ") }[0]} #{"  a\xFF".lstrip(" ").bytes.inspect} #{try { "a\xFF ".rstrip(" ") }[0]}"

# 4. tr, tr_s, count, delete, squeeze, strip, lstrip, rstrip
puts "tr_ascii: #{"hello world".tr("a-z", "A-Z")} #{"a-b".tr("a\\-b", "123")} #{"abc".tr("^a", "x")} #{"a^b".tr("^", "x")} #{"ab".tr("aba", "121")}"
puts "tr_nul: #{"a\0b\0c".tr("\0", "-").inspect} #{"a\0b".tr("^\0", "x").inspect} #{"abcdef".tr("a-c", "").inspect}"
puts "tr_bin: #{"\x00\x80\xFF".b.tr("\x80\xFF".b, "XY").bytes.inspect} #{"abc".tr("a", "\xFF".b).bytes.inspect}"
puts "tr_utf8: #{"caf\u00E9".tr("\u00E9", "e")} #{"abc".tr("b", "\u00E9")} #{"あいう".tr("あ-お", "1-5")}"
puts "tr_s: #{"aaabbb".tr_s("a", "b")} #{"hello   world".tr_s("a-z ", "A-Z_")} #{"aaa".tr_s("a", "").inspect} #{"a\0\0b".tr_s("\0", "-").inspect}"
puts "tr_err: #{try { "abc".tr("z-a", "x") }[0]} #{try { "abc".tr("a-z", "9-0") }[0]} #{try { "abc".tr_s("a-z", "9-0") }[0]}"
puts "tr_enc_err: #{try { "caf\u00E9".tr("a", "\xFF".b) }[0]}"
puts "count: #{"hello world".count("a-z")} #{"hello world".count("a-z", "^aeiou")} #{"あいうえお".count("あ-お", "^い")} #{"a\0b\0".count("\0")}"
puts "delete: #{"hello world".delete("a-z", "^aeiou")} #{"あいうえお".delete("あ-お", "^い")} #{"a\0b".delete("\0").inspect}"
puts "squeeze: #{"aaabbbccc".squeeze} #{"aaabbbccc".squeeze("a-z", "b-z")} #{"ああいいうう".squeeze("あ-お", "^い")}"
puts "strip_n: #{"abccba".strip("a-z", "^c")} #{"abccba".lstrip("a-z", "^c")} #{"abccba".rstrip("a-z", "^c")}"
puts "cset_err: #{try { "abc".count("あ-お", "z-a") }[0]} #{try { "abc".delete("あ-お", "z-a") }[0]} #{try { "abc".squeeze("あ-お", "z-a") }[0]}"

# 5. Case transforms (ASCII, Unicode, Turkic, binary, casecmp?)
puts "case_ascii: #{"Hello World 123!".upcase} | #{"Hello World 123!".downcase} | #{"Hello World 123!".swapcase} | #{"hELLO wORLD".capitalize}"
puts "case_nul: #{"a\0B\0c".upcase.bytes.inspect} #{"A\0b\0C".downcase.bytes.inspect} #{"a\0B".capitalize.bytes.inspect}"
puts "case_bin: #{"a\xFFb".b.upcase.bytes.inspect} #{"A\xFFb".b.downcase.bytes.inspect} #{"a\xFFb".b.capitalize.bytes.inspect}"
puts "case_uni: #{"\u00DF".upcase} #{"\u00DF".capitalize} #{"\u00DF".swapcase} #{"\u00DF".downcase(:fold)}"
puts "case_lig: #{"\uFB03".upcase} #{"\uFB03".capitalize} #{"\u0390".upcase.bytesize} #{"\u0130".downcase.bytes.inspect} #{"\u01C5".swapcase} #{"\u01C6".capitalize}"
puts "case_turkic: #{"iI".upcase(:turkic).bytes.inspect} #{"iI".downcase(:turkic).bytes.inspect} #{"iI".capitalize(:turkic).bytes.inspect} #{"iI".swapcase(:turkic).bytes.inspect}"
puts "casecmp_p: #{"Hello World 0123456789".casecmp?("hELLO wORLD 0123456789")} #{"Hello World 0123456789".casecmp?("hELLO wORLD 0123456780")}"
puts "casecmp_p_uni: #{"\u00DF".casecmp?("SS")} #{"a\u00DF".casecmp?("ASS")} #{"caf\u00C9".casecmp?("CAF\u00E9")} #{"ab".casecmp?("ab\u00E9")} #{"a\0B".casecmp?("A\0b")}"
puts "casecmp_p_bin: #{"abc".b.casecmp?("ABC")} #{"\xFFa".b.casecmp?("\xFFA".b)} #{"\xFFa".b.casecmp?("\xFF".b)}"

# 6. Slicing and mixed UTF-8 char counting (SWAR re-entry)
fresh = "abcdefghij" + "klmnopqrst"
puts "slice_fresh: #{fresh[3, 5]} #{fresh[10, 50]} #{fresh[-5, 3]} #{fresh[20, 5].inspect} #{fresh[21, 5].inspect}"
u_str = "あいうえおかきくけこ"
puts "slice_utf8: #{u_str[2, 4]} #{u_str[5, 100]} #{u_str[3..-1]} #{u_str[-3, 2]}"
mixed = "a" * 16 + "é" + "b" * 24 + "あ" + "c" * 16 + "Z"
puts "mixed_idx: #{mixed.index("Z")} #{mixed.rindex("Z")} #{mixed.length}"

# 7. gsub (0-match, same-length, backslash escapes, empty pattern, $~)
"abc" =~ /b/
g0 = "hello world".gsub("zzz", "yyy")
puts "gsub_0: #{g0} #{$~ == nil}"
g1 = "foo bar foo baz".gsub("foo", "FOO")
puts "gsub_same: #{g1} #{$~.to_s}"
# Same-length gsub while tracking $~ across repeated allocations
gs_acc = 0
20.times do |k|
  t = ("aa bb aa " + k.to_s).gsub("aa", "AA")
  gs_acc += t.bytesize + ($~.begin(0) || 0)
end
puts "gsub_same_match_gc: #{gs_acc}"
g2 = "foo bar foo".gsub("foo", "\\&")
g3 = "foo bar foo".gsub("foo", "\\\\x")
g4 = "a\0b\0a\0".gsub("a\0", "X\0")
puts "gsub_esc: #{g2} | #{g3} | #{g4.bytes.inspect}"
puts "gsub_empty: #{"ab".gsub("", "-")} #{"\xFFa".b.gsub("z", "y").encoding.name}"

# 8. scrub / scrub!
long_ascii = "abcdefghij" * 4
puts "scrub_ok: #{long_ascii.scrub == long_ascii} #{long_ascii.scrub("\xFF") == long_ascii}"
puts "scrub_bad: #{"a\xFFb\xE3\x81c".scrub("?")} #{try { "a\xFFb".scrub("\xFF") }[0]}"
mut = +"a\xFFb"
mut.scrub!("X")
puts "scrub_bang: #{mut} #{"\xFF".b.scrub("?").bytes.inspect}"
puts "scrub_blk: #{"a\xFFb".scrub { |b| "<#{b.bytesize}>" }}"

# 9. codepoints, chars, reverse
puts "cp_ascii: #{"A\0z".codepoints.inspect} #{"".codepoints.inspect}"
puts "cp_bin: #{"\x00\xFF".b.codepoints.inspect}"
puts "cp_utf8: #{"a\u00E9あ".codepoints.inspect} #{try { "a\xFF".codepoints }[0]}"
puts "cp_utf8_mb: #{"\u00E9あ\u{1F600}z\u00E9\u{10FFFF}".codepoints.inspect}"
puts "cp_utf8_big: #{("\u{1F600}" * 500).codepoints.length} #{("\u{1F600}" * 500).codepoints.uniq.inspect}"
puts "cp_utf8_err: #{try { "\xFF".codepoints }[0]} #{try { "a\xF0\x9F\x98".codepoints }[0]} #{try { "\xC0\xAF".codepoints }[0]} #{try { ("\u{1F600}" * 500 + "\xFF").codepoints }[0]}"
puts "chars: #{"a\0b".chars.map(&:bytes).inspect} #{"a\u00E9\xFF".chars.map(&:bytes).inspect} #{"\xC3\xA9".b.chars.map(&:bytes).inspect}"
puts "rev: #{"abcdef".reverse} #{"".reverse.inspect} #{"a\0b\0c".reverse.bytes.inspect} #{"a\u00E9あ".reverse} #{"\x01\x80\xFF".b.reverse.bytes.inspect}"

# 10. Large (> 1024 bytes) exact-sized shrinkage paths for tr, tr_s, delete, squeeze
big_a = "a" * 2000
big_ab = ("a" * 1000) + "b" + ("a" * 1000)
big_tr_s = ("a" * 1200) + "bbb" + ("a" * 1200)
big_bin = ("\xFF".b * 1500) + "\x01".b + ("\xFF".b * 500)
puts "big_tr_del: #{big_a.tr("a", "").inspect} #{big_ab.tr("a", "").inspect} #{big_bin.tr("\xFF".b, "").bytes.inspect} #{big_bin.tr("\xFF".b, "").encoding.name}"
puts "big_tr_s: #{big_a.tr_s("a", "b").inspect} #{big_tr_s.tr_s("a", "b").inspect} #{big_a.tr_s("a", "").inspect} #{big_ab.tr_s("a", "").inspect}"
puts "big_tr_s_bin: #{big_bin.tr_s("\xFF".b, "\xFE".b).bytes.inspect} #{big_bin.tr_s("\xFF".b, "\xFE".b).encoding.name}"
puts "big_delete: #{big_a.delete("a").inspect} #{big_ab.delete("a").inspect} #{big_ab.delete("a-z", "^b").inspect} #{big_bin.delete("\xFF".b).bytes.inspect}"
puts "big_squeeze: #{big_a.squeeze.inspect} #{big_ab.squeeze.inspect} #{big_tr_s.squeeze("a").inspect} #{big_tr_s.squeeze("a-z", "^b").inspect} #{big_bin.squeeze.bytes.inspect}"
big_u = ("あ" * 600) + "い" + ("あ" * 600)
big_u_only = "あ" * 600
big_u_run = ("あ" * 400) + ("い" * 400) + ("う" * 400)
puts "big_u_del: #{big_u_only.delete("あ").inspect} #{big_u.delete("あ").inspect} #{big_u.delete("あ-お", "^い").inspect}"
puts "big_u_sq: #{big_u_only.squeeze.inspect} #{big_u.squeeze.inspect} #{big_u_run.squeeze("あ").length} #{big_u_run.squeeze("あ-お", "^い").length}"
