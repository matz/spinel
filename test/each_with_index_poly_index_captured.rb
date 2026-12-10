# spinel: gc-stress
def keep(&b) = b

def mapped(xs) = xs.each_with_index.map { |x, i| keep { [x, i] } }.map(&:call)
def spawned(xs) = xs.each_with_index.map { |x, i| Thread.new { i * 10 }.value }
def selected(xs); ps = []; r = xs.each_with_index.select { |x, i| ps << keep { i }; i > 0 }; [r, ps.map(&:call)]; end
def plain(xs) = xs.each_with_index.map { |x, i| i + 1 }

p mapped([1, 2]), mapped(1..2)
p spawned([1, 2]), spawned(1..2)
p selected([1, 2]), selected(1..2)
p plain([1, 2]), plain(1..2)
