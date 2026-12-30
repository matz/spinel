# A filter returns the range element even when the block changes its parameter.
p (1..4).select { |x| x += 10; x > 11 }
p (1..4).reject { |x| x += 10; x > 11 }
p (1..4).select { |x| x = nil if x == 2; x }
p (1..4).reject { |x| x = nil if x == 2; x }
p (1...4).filter { |x| x = -x; x.odd? }
