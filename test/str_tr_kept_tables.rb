# tr and tr_s keep the tables of an ASCII pair of sets for the calls after it
# (a few pairs per thread, keyed on the sets' bytes). Each call must answer as
# a fresh build would: the same pair over a BINARY and a UTF-8 receiver, over
# one with multibyte characters (no kept tables there), a pair that displaced
# another and comes back, sets built at run time, a delete pair, negation,
# ranges, an embedded NUL, sets too long to keep, and an invalid range, which
# raises at every call.
pairs = [["_", "-"], ["+/", "-_"], ["a-y", "b-z"], ["^a-z", "*"], ["lo", ""], ["el", "ip"], ["\0", "0"]]
words = ["snake_case_name", "a+b/c==", "hello world", "Hello, World!", "a\0b\0c", "", "zzz"]
3.times do
  pairs.each do |f, t|
    words.each do |w|
      p [w.tr(f, t), w.tr_s(f, t), w.b.tr(f, t).encoding, w.b.tr_s(f, t), (+w).tr!(f, t), (+w).tr_s!(f, t)]
    end
  end
end
# the same pairs, built at run time, and over receivers with non-ASCII characters
dyn = pairs.map { |f, t| [f.dup << "", t.dup << ""] }
dyn.each { |f, t| p ["café_über+x".tr(f, t), "naïve_lo".tr_s(f, t), "\xff_\x80".b.tr(f, t)] }
# a BINARY receiver with high bytes and a negated set (the 128 bytes above ASCII are in it)
p "\xfe\x41\x7f".b.tr("^A", "."), "\xfe\x41\x7f".b.tr("^A", "").bytes, "abc".tr("^b", ".")
# sets longer than the kept key
long_f = ("a".."z").to_a.join + ("A".."Z").to_a.join + ("0".."9").to_a.join + "_-"
long_t = long_f.reverse
2.times { p "Ruby_3-x".tr(long_f, long_t), "Ruby_3-x".tr(long_f, "") }
# an invalid range raises each time, kept or not
2.times do
  begin
    "abc".tr("z-a", "x")
  rescue ArgumentError => e
    p e.message
  end
end
p "abc".tr("a-c", "A-C"), "abc".tr("a-c", "A-C")
