# spinel: int64
# spinel: not-cruby -- an Integer result past the word raises in the default mode.
# Range#first(n) of an endless Range walked past 2**63 - 1 reaches an
# Integer the word does not hold: a RangeError in the default mode, where
# the walk stopped at its sentinel end and answered fewer. (The .expected
# is Spinel's; CRuby answers the Bignums, pinned by
# promote_range_first_n_past_word.rb.) A range with an end stops inside it.
def rid(x) = x
def n(x) = x
def t(label)
  print label, ": "
  p yield
rescue RangeError => e
  puts "RangeError #{e.message}"
end
e = rid(9223372036854775806..)
t("2") { e.first(n(2)) }
t("3") { e.first(n(3)) }
t("small") { rid(1..).first(n(3)) }
t("bounded") { rid(9223372036854775805..9223372036854775807).first(n(4)) }
t("wide") { rid(0..9223372036854775807).first(n(3)) }
t("literal") { (9223372036854775806..).first(n(3)) }
# a boxed Range walks as the typed one does
def box(x) = x
box("s")
t("boxed") { box(9223372036854775806..).first(n(3)) }
