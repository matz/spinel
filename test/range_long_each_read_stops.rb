# spinel: int64
# A blockless each over an Integer Range too long to list, read by first,
# take, include? or lazy, stops where the read stops.
def pass(x) = x
p pass(0..9223372036854775807).each.first(2)
p pass(0..9223372036854775807).each.first
p pass(0..9223372036854775807).each.take(3)
p pass(0..9223372036854775807).each.include?(3)
p pass(0..9223372036854775807).each.member?(4)
p pass(0..9223372036854775807).each.lazy.map { |x| x * 2 }.first(2)
r = 0..9223372036854775807
p r.each.first(2)
p pass(1..5).each.first(2)
p pass(1...1).each.first
p pass(1..5).each.include?(9)
