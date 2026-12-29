# A stage after each_slice or each_cons on a literal waits for the call that forces the chain.
log = []
p (1..4).lazy.each_slice(2).map { |s| log << s; s.sum }.first(1), log
log = []
p [1, 2, 3, 4].lazy.each_slice(2).select { |s| log << s; true }.first(1), log
p (1..4).lazy.each_cons(2).reject { |a, b| a == 1 }.to_a
p (1..4).lazy.each_slice(2).to_a, (1..4).lazy.each_slice(2).first(1), (1..4).lazy.each_cons(2).map(&:sum).to_a
p [3, 4].lazy.each_slice(1).sum { |s| s[0] }
