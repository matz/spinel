# each_with_object with no block is a stage of a Lazy, and so is a with_index after it.
log = []
r = [1, 2].lazy.map { |x| log << x; x }.each_with_object([]).with_index
p r.class, log
p r.to_a
p [1, 2].lazy.each_with_object([]).with_index.class
p [1, 2].lazy.each_with_object([]).with_index { |x, i| p [x, i] }.first(1)
a = [1, 2, 3]
p a.lazy.each_with_object([]) { |x, m| m << x }
p a.lazy.map { |x| x * 2 }.with_object({}) { |x, m| m[x] = 1 }
p a.lazy.each_with_object(:m).to_a, a.lazy.with_object(:m).first(2)
p a.lazy.each_with_object([]).with_index { |(x, m), i| m << x * i }.to_a
p a.lazy.each_with_object([]).with_index(5).map { |(x, m), i| x + i }.first(2)
p a.each_with_object([]).with_index { |(x, m), i| m << x * i }
p (1..).lazy.with_object(:z).with_index.first(2)
def f(a) = a.lazy.each_with_object(+"").with_index { |(x, m), i| m << "#{x}#{i}" }
r = f([1, 2])
p r.class, r.to_a
p [5, 6].lazy.with_object([]).each_with_index { |(x, m), i| p [x, m, i] }.first(1)
p [5, 6].lazy.each_with_object([]).with_index { |pair, i| p [pair, i] }.map { |x, m| x }.first(1)
p [5, 6].each_with_object([]).with_index(1) { |(x, m), i| m << x * i }
