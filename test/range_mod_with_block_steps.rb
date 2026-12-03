# Range#% with a block is Range#step: it walks the members by the stride
# and answers the range, for a Float Range and an Integer one.
p((1.0..2.0).%(0.5) { |x| p x })
p((1..7).%(3) { |x| p x })
p((0.0...1.0).%(0.25) { |x| p x * 2 })
p((1..2.0).%(0.5) { |x| p x })
acc = []
(10..20).%(5) { |x| acc.push(x) }
p acc
