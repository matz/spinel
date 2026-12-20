# inject with a seed whose block can `next` a value of another kind
# answers either, boxed.
p [1, 2].inject(0) { |a| next "s" if ARGV.size > 99; a + 1 }
p [1, 2].inject(0) { |a, b| next Object.new if ARGV.size > 99; a + b }
p [1, 2].reduce(0) { next "s" if ARGV.size > 99; _1 + _2 }
p [1, 2, 3].inject(0) { |a, b| next "x#{a}" if b == 3; a + b }
p [1.5].inject(1.0) { |a, b| next :no if a > 9; a * b }
