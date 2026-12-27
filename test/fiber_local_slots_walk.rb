# The walks of an Enumerator have the Thread#[] slots of their caller, and next has its own
Thread.current[:x] = 5
e = Enumerator.new { |y| y << Thread.current[:x]; y << 6; y << Thread.current[:x] }
def t(n) = puts("#{n}: #{yield.inspect}")
t(:include) { e.include?(5) }
t(:member) { e.member?(5) }
t(:find) { e.find { true } }
t(:detect) { e.detect { |v| v == 5 } }
t(:find_index) { e.find_index(5) }
t(:take_while) { e.take_while { |v| v == 5 } }
t(:take) { e.take(1) }
t(:first) { e.first }
t(:first2) { e.first(2) }
t(:one) { e.one? { |v| v == 6 } }
t(:all) { e.all? }
t(:any) { e.any? { |v| v == 5 } }
t(:none) { e.none?(5) }
t(:each_slice) { e.each_slice(2).first }
t(:each_cons) { e.each_cons(2).to_a }
t(:zip) { [1, 2].zip(e) }
t(:zip_self) { e.zip([1, 2, 3]) }
t(:lazy) { e.lazy.map { |v| [v, Thread.current[:x]] }.first(1) }
t(:lazy_sel) { e.lazy.select { |v| v == 5 }.to_a }
t(:with_index) { e.with_index(1).to_a }
t(:each_entry) { e.each_entry.to_a }
t(:inject) { e.inject { |a, b| [a, b] } }
t(:min) { e.min }
t(:sum) { e.sum }
t(:to_set) { e.to_set.size }
t(:chunk) { e.chunk_while { |a, b| a < b }.to_a }
t(:next) { n = Enumerator.new { |y| y << Thread.current[:x] }; n.next }
t(:peek) { n = Enumerator.new { |y| y << Thread.current[:x] }; n.peek }
t(:size) { e.size }
t(:produce) { Enumerator.produce(0) { |v| v + Thread.current[:x].to_i }.take(3) }
t(:cycle) { e.cycle.first(4) }
t(:write) { Enumerator.new { |y| Thread.current[:w] = 3; y << 1 }.include?(1); Thread.current[:w] }
t(:in_fiber) { Fiber.new { Thread.current[:x] = 8; [e.first, e.include?(8), e.next] }.resume }
