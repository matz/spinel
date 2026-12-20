# A fetch block whose Integer or Float parameter the block may write nil to:
# the missed index or key is bound with room for the nil, and a block that
# answers that parameter answers nil.
q = [1].fetch(5) { |j| next 3.5 if j == 5; j = nil if ARGV.size > 99; 1 }
p q
p [1].fetch(5) { |j| j = nil if j == 5; j }
p [1].fetch(7) { |j| j = nil if j == 5; j }
p [1.5].fetch(3) { |j| j = nil if j == 3; j }
p [1].fetch(-9) { |j| j = nil if ARGV.size > 9; j * 2 }
p({ 1 => 2 }.fetch(5) { |k| k = nil if k == 5; k })
p({ 1 => 2 }.fetch(7) { |k| k = nil if k == 5; k })
p({ 1 => 2 }.fetch(1) { |k| k = nil if k == 5; k })
