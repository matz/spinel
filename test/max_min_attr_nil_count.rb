# Array#max, #min, #flatten and #cycle given an attribute nothing writes,
# whose reader answers nil, take it as the count left out, as CRuby does.
class Cfg
  attr_accessor :n
end
class Lim
  attr_reader :k
end
p [3, 1, 2].max(Cfg.new.n)
p [3, 1, 2].min(Cfg.new.n)
p [[1, [2]], 3].flatten(Lim.new.k)
c = Cfg.new
p [5, 9, 7].max(c.n)
p({ a: 1, b: 2 }.max(Lim.new.k))
n = 0
[1, 2].cycle(Lim.new.k) { |x| n += x; break if n > 5 }
p n
