# The walk has no upper limit, but a reader of the Range can still
# distinguish an explicit Float endpoint from an omitted one.
infinity = Float::INFINITY
items = [2..Float::INFINITY, 2..infinity, "other"]
2.times do |i|
  r = items[i]
  p r.end, r.last, r.max
end
def endpoints(r) = [r.end, r.last, r.max]
p endpoints(1..3)
p endpoints(1..Float::INFINITY)
p (2..Float::INFINITY).first(3)
p (2..).end
p (1..-Float::INFINITY).end
p (1..Float::INFINITY).end
