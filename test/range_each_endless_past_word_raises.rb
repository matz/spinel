# spinel: int64
# spinel: not-cruby -- an Integer result past the word raises in the default mode.
# Range#each with a block on an endless Range walked past 2**63 - 1 reaches
# an Integer the word does not hold: a RangeError in the default mode, where
# the walk stopped at its sentinel end. (The .expected is Spinel's; CRuby
# answers the Bignums, pinned by promote_range_each_endless_past_word.rb.) A
# block that takes no value walks on, and a range with an end stops inside it.
def endless(b) = (b..)
def endless_x(b) = (b...)
def t(label, a)
  yield
  print label, ": "
  p a
rescue RangeError => e
  print label, ": "
  puts "RangeError #{e.message} after #{a.inspect}"
end

n = 0
(9223372036854775806..).each { n += 1; break if n > 4 }
p n
n = 0
endless(9223372036854775806).each { n += 1; break if n > 6 }
p n
a = []
t("bounded", a) { (9223372036854775805..9223372036854775807).each { |i| a << i } }
a = []
t("small", a) { endless(5).each { |i| a << i; break if i > 7 } }
a = []
t("method", a) { endless(9223372036854775806).each { |i| a << i; break if a.size > 2 } }
a = []
t("exclusive", a) { endless_x(9223372036854775806).each { |i| a << i; break if a.size > 3 } }
a = []
r = (9223372036854775805..)
t("local", a) { r.each { |i| a << i.to_s; break if a.size > 3 } }
a = []
t("break at the end", a) { endless(9223372036854775806).each { |i| a << i; break if i == 9223372036854775807 } }
