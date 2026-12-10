# spinel: gc-stress
def keep(&b) = b

def found(xs) = xs.each_with_index.find { |x, i| keep { x }.call == 2 }
def found_one(xs) = xs.each.find { |x| keep { x }.call == 2 }
def taken(xs) = xs.each.take_while { |x| keep { x }.call < 2 }
def lazy_mapped(xs) = xs.lazy.map { |x| keep { x } }.to_a.map(&:call)
def lazy_selected(xs) = xs.lazy.select { |x| keep { x }.call > 1 }.to_a
def lazy_dropped(xs) = xs.lazy.drop_while { |x| keep { x }.call < 2 }.to_a
def range_lazy = (1..Float::INFINITY).lazy.map { |x| keep { x } }.first(2).map(&:call)
def lazy_local(xs) = xs.lazy.map { |x; y| y = x; keep { y } }.to_a.map(&:call)
def take_while_with_index_local(xs); r = []; v = xs.take_while.with_index { |x, i; y| y = x; r << keep { y }; i < 2 }; [v, r.map(&:call)]; end

p found([1, 2])
p found_one([1, 2])
p taken([1, 2])
p lazy_mapped([1, 2])
p lazy_selected([1, 2])
p lazy_dropped([1, 2])
p range_lazy
p lazy_local([1, 2])
p take_while_with_index_local([5, 6, 7])
