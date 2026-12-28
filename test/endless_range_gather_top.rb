# spinel: int64
# An endless Range at the word's top gathers its last member, `...` too, before it raises
def m(r) = r.map { |x| break x }
p m(9223372036854775807...), m(9223372036854775807..), m(5...5)
def s(r) = r.select { |x| break x if x == 9223372036854775807; true }
p s(9223372036854775805...), s(9223372036854775805..)
p m(1..10**15), (1..10**15).map { |x| break x if x > 3 }
