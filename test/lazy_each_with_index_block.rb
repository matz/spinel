# `each_with_index { }` on a lazy chain with a stage forces it as
# `each { }` does, with a with_index stage ahead of the block: each item
# the stages pass runs the block with its index as it comes, and the call
# answers nil (a `break` answers its value). Over a source that does not
# end it was refused as a chain held in a variable.

p (1..Float::INFINITY).lazy.map { _1 * 2 }.each_with_index { |v, i| break [v, i] if v > 7 }
p (1..).lazy.select(&:odd?).each_with_index { |v, i| next if i.odd?; break [v, i] if v > 7 }
p [1, 2, 3].lazy.map { _1 * 2 }.each_with_index { |v, i| print v, ":", i, " " }
p [1, 2, 3].lazy.select(&:odd?).each_with_index { |v, i| print v + i, " " }
p [1, 2].lazy.map { [_1, -_1] }.each_with_index { |(a, b), i| print a, b, i, " " }
s = (1..Float::INFINITY).lazy.map { _1 * 3 }
p s.each_with_index { |v, i| break [v, i] if i == 2 }
p [1, 2].lazy.map { _1 * 5 }.each_with_index { |x| print x, " " }
p [1, 2].lazy.map { _1 * 5 }.each_with_index { |*x| print x, " " }
p [1, 2].lazy.map { [_1] }.each_with_index { |x| print x, " " }
