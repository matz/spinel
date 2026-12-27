# spinel: int64
# No member is read, so an end at the least Integer is not stepped below.
p (...(-9223372036854775807 - 1)).lazy.map { |x| x }.first(0)
