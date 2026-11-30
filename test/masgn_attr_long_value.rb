# A multiple assignment to attribute writers whose one right side is a long
# parenthesized sequence: run once, and the C builds.
Pair = Struct.new(:a, :b)
pair = Pair.new
log = []
pair.a, pair.b = (log.push(:value_one, :value_two, :value_three, :value_four); log.push(:x, :y, :z); log.size)
p pair
