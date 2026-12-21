# A fold over an Array or Hash seed whose block can `next` a value of
# another kind answers either, boxed.
p [1, 2].reduce([]) { |m, v| next 1..2 if ARGV.size == 99; m.push(v) }
p [1, 2].inject([]) { |m, v| next 1..2 if ARGV.size == 99; m.push(v) }
p [1, 2].reduce([]) { |m, v| next 1..2 if v == 2; m.push(v) }
p [1, 2, 3].reduce([0]) { |m, v| next "s#{v}" if v == 3; m + [v] }
p [1, 2].reduce({}) { |h, v| next :done if v == 2; h[v] = v * 2; h }
p [1, 2].reduce({}) { |h, v| next nil if ARGV.size == 99; h.merge(v => v) }
p [3, 4].reduce([]) { next _1.size if _2 == 4; _1 << _2 }
p [1, 2].reduce([]) { |m, v| next [v, v] if v == 2; m << v }
