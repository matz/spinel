a = [3, 1, 2]
p a.cycle(1).with_index { |x, i| }
p a.cycle(2).with_index(5) { |x, i| }
p a.cycle(0).with_index { |x, i| }
p a.cycle(1).each_with_index { |x, i| }
c = a.cycle(1)
p c.each { |x| }
p c.with_index { |x, i| }
p c.each_with_index { |x, i| }
p a.cycle(2).each { |x| }
p({a: 1}.cycle(1).with_index { |x, i| })
p (1..2).cycle(1).with_index { |x, i| }
n = 0
r = a.cycle(2).with_index { |x, i| n += x * i }
p [r, n]
p a.cycle(1).each_with_object([]) { |x, m| m << x }
p a.cycle(1).map { |x| x * 2 }
p a.cycle(1) { |x| }
