# spinel: int64
# Range#each with a block walks an endless Range on past 2**63 - 1 into
# Bignums, as CRuby does, where the walk stopped at its sentinel end; a
# block that takes no value walks on as well.
def endless(b) = (b..)
def endless_x(b) = (b...)

n = 0
(9223372036854775806..).each { n += 1; break if n > 4 }
p n
n = 0
endless(9223372036854775806).each { n += 1; break if n > 6 }
p n
a = []
(1..3).each { |i| a << i }
p a
a = []
endless(5).each { |i| a << i; break if i > 7 }
p a
a = []
endless(9223372036854775806).each { |i| a << i; break if a.size > 2 }
p a
a = []
endless_x(9223372036854775806).each { |i| a << i; break if a.size > 3 }
p a
a = []
r = (9223372036854775805..)
r.each { |i| a << i.to_s; break if a.size > 3 }
p a
a = []
(9223372036854775806..).each { |i| a << i * 2; break if a.size > 2 }
p a
a = []
endless(9223372036854775806).each { |i| a << i; break if i == 9223372036854775807 }
p a
