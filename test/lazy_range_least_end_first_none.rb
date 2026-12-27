# spinel: int64
# With no member to read, a lazy Range's end, the least Integer, is not stepped below.
p (...(-9223372036854775807 - 1)).lazy.map { |x| x }.first(0)
