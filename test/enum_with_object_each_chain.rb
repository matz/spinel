$c = 0
e = Enumerator.new { |y| $c = 1; y << 5; $c = 2; y << 6; $c = 3; y << 7 }
memo = []
r = e.each_with_object(memo).each { |x, mm| mm << x * 2 }
p [r, memo, r.equal?(memo)]
r2 = e.with_object([]).each { |x, mm| mm << x }
p r2
r3 = e.each_with_object({}).each { |x, h| h[x] = x.to_s }
p r3
r4 = e.each_with_object([]).each { |x, mm| mm << x; break mm if x == 6 }
p [r4, $c]
r5 = e.with_object(0).each { |x, n| n + x }
p r5

m = Enumerator.new { |y| y.yield 1, 2; y.yield 3, 4 }
p m.each_with_object([]).each { |pair, acc| acc << pair }
p m.with_object([]).each { |(a, b), acc| acc << a + b }

f = Enumerator.new { |y| i = 0; loop { y << (i += 1) } }
p f.each_with_object([]).each { |x, acc| acc << x; break acc if acc.size == 3 }
p f.with_object([]).each { |x, acc| break acc if x > 4; acc << x * x }

a = [1, 2, 3].each
p a.each_with_object([]).each { |x, acc| acc.unshift(x) }
p a.with_object([]).each { |x, acc| acc << -x }
h = { a: 1, b: 2 }.each
p h.each_with_object([]).each { |(k, v), acc| acc << "#{k}=#{v}" }

# A block that can break sends map and select through a walk of the
# Enumerator's each, whose block takes each element and the memo together
p([5].each_with_object(6).map { |x, m| break 9 if false; [x, m] })
p({ 1 => 5 }.each_with_object(6).map { |kv, m| break 9 if false; [kv, m] })
p([7].each_with_object(6).map { |x, m| break 9 if x > m; x })
p({ 1 => 7 }.each_with_object(6).select { |kv, m| break 9 if kv[1] > m; true })
p([1, 2].each_with_object(6).reject { |x, m| break 9 if x > m; x > 1 })
w = [5].each_with_object(6)
w.each { |*x| p x }
w.each { |x| p x }
