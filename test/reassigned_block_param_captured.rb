# a block parameter the block assigns another kind of value to, captured by a
# nested block or lambda, is a variable of its own in every iteration
u = Array.new(2) { |i| (i = 1 << 70) if ARGV.size > 99; Array.new(2) { |j| i * 2 + j } }
p u
p Array.new(2) { |i| i = "s" if i == 1; i }
p Array.new(2) { |i| i = nil if i == 1; i }
p Array.new(2) { |i| i = 1.5 if i == 1; i }
p Array.new(2) { |i| i = 2 ** 80 if i == 1; i }
p Array.new(2) { |i| i += 1 << 66; f = -> { i }; f.call }
p Array.new(2) { |i| [1, 2].map { |x| i = 1 << 70 if x == 2; i + x } }
2.times { |i| [1, 2].each { |x| i = 1 << 70 if x == 2; p i + x } }
p [5, 6].map { |i| [1, 2].map { |x| i = 1 << 70 if x == 2; i + x } }
p (5..6).map { |i| [1, 2].map { |x| i = 1 << 70 if x == 2; i + x } }
p 2.times.map { |i| [1, 2].map { |x| i = 1 << 70 if x == 2; i + x } }
[3, 4].each_with_index { |v, i| [1, 2].each { |x| i = 1 << 70 if x == 2; p i + x } }
fs = []
3.times { |i| i = i + 10 if i == 1; fs << -> { i += 1 } }
p fs.map(&:call), fs.map(&:call)
gs = []
[1, 2].each { |v| gs << proc { v }; v = v * 5 }
p gs.map(&:call)
hs = Array.new(3) { |i| i = "s" if i == 1; -> { i } }
p hs.map(&:call)
ks = [1, 2].map { |i| i = 1 << 70 if i == 1; -> { i } }
p ks.map(&:call)
def y3 = [yield(1), yield(2)]
p y3 { |i| i = [i] if i == 1; -> { i } }.map(&:call)
pr = proc { |i| i = "q" if i == 1; [1].map { |x| [x, i] } }
p pr.call(1), pr.call(2)
{ a: 1, b: 2 }.each { |k, v| v = v.to_s if k == :a; [0].each { |z| p [k, v, z] } }
