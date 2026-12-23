# A fill block whose values join kinds the receiver literal cannot hold
# (a `next` of another kind, a ternary of two) widens the literal.
p [1, 2, 3].fill(0..1) { |i| next Comparable if ARGV.size > 99; (i + 1).to_s }
p [1, 2, 3].fill(0..1) { |i| next :s if ARGV.size > 99; "x" }
p [1, 2, 3].fill(0..1) { |i| ARGV.size > 99 ? :s : i.to_s }
p [1, 2, 3].fill { |i| next 1.5 if i > 0; i }
p [1.5, 2.5].fill { |i| next "a" if i > 0; 0.5 }
