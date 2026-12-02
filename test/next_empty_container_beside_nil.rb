# An empty [] or {} a method returns, or a block `next`s, early beside nil
# on the other path answers the container, not nil.

def ret_empty(v)
  return [] if v.zero?
  nil
end
p ret_empty(0)
p ret_empty(1)

p(0.then { |v| next({}) if v.zero? })
p(1.then { |v| next({}) if v.zero? })
p(0.then { |v| next [] if v.zero? })
p(1.then { |v| next [] if v.zero? })
p(0.then { |v| next({}) unless v.nonzero? })
p(0.then { |v| next({}) if v.zero?; nil })
p(0.then { |v| next [] if v.zero?; nil })
p 0.then { |v| next [] if v.zero? }.size
p(0.then { |v| next [1] if v.zero?; nil })
p(0.then { |v| next [] if v.zero?; "s" })
p(0.then { |v| next Hash.new if v.zero? })
p(0.then { |v| next [] if v.zero?; next({}) if v == 1 })

def yield_zero = yield(0)
def yield_one = yield(1)
p(yield_zero { |v| next [] if v.zero? })
p(yield_one { |v| next [] if v.zero? })
p(yield_zero { |v| next({}) if v.zero? })
p(yield_one { |v| next({}) if v.zero?; nil })
x = yield_zero { |v| next [] if v.zero? }
x << 5 if x
p x

def map_yield(a) = a.map { |v| yield v }
p(map_yield([0, 1]) { |v| next [] if v.zero? })
p(map_yield([0, 1]) { |v| next({}) if v.zero?; "s" })
p([0, 1].filter_map { |v| next [] if v.zero? })

pr = proc { |v| next [] if v.zero? }
p pr.call(0), pr.call(1)
l = ->(v) { next({}) if v.zero?; nil }
p l.(0), l.(1)
