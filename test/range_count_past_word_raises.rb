# spinel: int64
# spinel: not-cruby -- an Integer result past the word raises in the default mode.
# Range#size and #count of an Integer Range holding 2**63 elements or more
# is an Integer past the word: a RangeError in the default mode, where the
# count saturated at 2**63 - 1. (The .expected is Spinel's; CRuby answers
# the Bignum, pinned by promote_range_count_past_word.rb.)
def rid(x) = x
def t(label)
  print label, ": "
  p yield
rescue RangeError => e
  puts "RangeError #{e.message}"
end
r = rid(0..9223372036854775807)
t("size") { r.size }
t("count") { r.count }
w = rid(-9223372036854775808..9223372036854775807)
t("wide size") { w.size }
t("one less") { rid(-9223372036854775808..9223372036854775806).size }
t("fits") { rid(0...9223372036854775807).size }
t("literal") { (0..9223372036854775807).size }
