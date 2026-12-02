# A seeded reduce / inject whose block answers nil answers nil: the
# accumulator holds the block's value, whatever the seed's kind.
def none = nil
def none_of(a) = nil
def big(a) = (a > 5 ? a : nil)
def loud = (puts "ran"; nil)

p [1].reduce({}) { |s, a| none }
p [1].reduce([]) { |s, a| none_of(a) }
p [1].reduce(0) { |s, a| none_of(a) }
p [1].reduce({ count: 0 }) { |s, a| none_of(a) }
p [1].reduce(0) { |s, a| nil }
p [1, 2].reduce(0) { |s, a| a > 5 ? a : nil }
p [1].reduce(0) { |s, a| big(a) }
p [1, 7].inject(0) { |s, a| big(a) }
p [1].each_with_object(0).reduce(0) { nil }
p [1.5, 2.5].reduce(0.0) { |s, a| a > 2 ? nil : s + a }
p [1].reduce(:a) { |s, a| nil }
p [1].reduce(true) { |s, a| none }
p [1, 2].inject(0) { |s, a| next nil if a == 2; s + a }
p [1, 2].reduce(0) { |s, a| loud }
p [1, 2].reduce({}) { |s, a| loud }
p (1..3).inject(0) { |s, a| big(a) }
p [1, 2, 3].inject(0) { |s, a| s.nil? ? a : (a == 2 ? nil : s + a) }
