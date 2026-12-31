def collect_kw(**kw) = kw
def collect_pos_kw(x, **kw) = [x, kw]
def take_kw(a:, k:) = [a, k]

class Box
  def collect_kw(**kw) = kw
end

h = { a: 1 }
p collect_kw(**h, k: (h[:a] = 2))

x = 0
p collect_kw(k: (x += 1), **{ q: x })

h2 = { a: 1 }
x = 1
p collect_pos_kw((x += 1), **h2, k: (h2[:a] = x + 10))

h3 = { a: 1 }
p take_kw(**h3, k: (h3[:a] = 2))

bh = ARGV.empty? ? { a: 1 } : nil
p collect_kw(**bh, k: (bh[:a] = 2))

o = ARGV.empty? ? Box.new : nil
h4 = { a: 1 }
p o&.collect_kw(**h4, k: (h4[:a] = 2))
