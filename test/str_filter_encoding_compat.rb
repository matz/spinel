# spinel: share
def check(label)
  p [label, yield]
rescue Exception => e
  p [label, e.class.name, e.message]
end

utf8 = "あいう"
bin = "\x80\x80".b
ascii_utf8 = "aabb"
ascii_bin = "aabb".b
us_ascii = (+"aabb").force_encoding("US-ASCII")
bad_us_ascii = (+"\x80\x80").force_encoding("US-ASCII")
bad_utf8 = "\xFF\xFF"

check("count utf8 x bin") { utf8.count(bin) }
check("count bin x utf8") { bin.count(utf8) }
check("count ascii_utf8 x bin") { ascii_utf8.count(bin) }
check("count ascii_bin x utf8") { ascii_bin.count(utf8) }
check("count utf8 x multi bin") { utf8.count("a", bin) }
check("count bad_utf8 x bin") { bad_utf8.count(bin) }
check("count bin x bad_utf8") { bin.count(bad_utf8) }
check("count ascii_bin x bad_utf8") { ascii_bin.count(bad_utf8) }
check("count utf8 x bad_utf8_then_bin") { utf8.count(bad_utf8, bin) }
check("count utf8 x bin_then_bad_utf8") { utf8.count(bin, bad_utf8) }
check("count us_ascii x bin") { us_ascii.count(bin) }
check("count bad_us_ascii x utf8") { bad_us_ascii.count(utf8) }
check("count empty_bin x bad_utf8") { "".b.count(bad_utf8) }

check("delete utf8 x bin") { utf8.delete(bin) }
check("delete bin x utf8") { bin.delete(utf8) }
check("delete ascii_utf8 x bin") { ascii_utf8.delete(bin) }
check("delete ascii_bin x utf8") { ascii_bin.delete(utf8) }
check("delete ascii_bin x bad_utf8") { ascii_bin.delete(bad_utf8) }
check("delete empty_bin x bad_utf8") { "".b.delete(bad_utf8) }

check("squeeze utf8 x bin") { utf8.squeeze(bin) }
check("squeeze bin x utf8") { bin.squeeze(utf8) }
check("squeeze ascii_utf8 x bin") { ascii_utf8.squeeze(bin) }
check("squeeze ascii_bin x utf8") { ascii_bin.squeeze(utf8) }
check("squeeze ascii_bin x bad_utf8") { ascii_bin.squeeze(bad_utf8) }
check("squeeze bad_us_ascii x ascii") { bad_us_ascii.squeeze("a").bytes }
check("squeeze bad_us_ascii x utf8") { bad_us_ascii.squeeze(utf8) }
check("squeeze empty_bin x bad_utf8") { "".b.squeeze(bad_utf8) }
