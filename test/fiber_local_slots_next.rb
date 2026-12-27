# next beside a walk of the same Enumerator, each has the right Thread#[] slots
Thread.current[:x] = 5
e = Enumerator.new { |y| y << Thread.current[:x]; y << 6 }
p e.each_slice(2).next
p e.with_index.next
p e.map.next
p [1, 2].each.with_index(1).next
n = e.dup
p n.next, n.find { true }, n.next, n.include?(5)
e.rewind
p e.next, e.first, e.next
p e.size, e.each_with_object([]).next
p e.each_slice(2).include?([5, 6]), e.with_index.find { true }
def each2 = block_given? ? yield(Thread.current[:x]) : to_enum(:each2)
p each2.next, each2.include?(5), each2.to_a, each2.find { true }
f = Fiber.new { Thread.current[:x] = 9; Fiber.yield e.find { true }; [e.find { true }, Thread.current[:x]] }
p f.resume, e.find { true }, f.resume, Thread.current[:x]
g = Enumerator.new { |y| y << e.find { true }; Thread.current[:x] = 3; y << e.find { true } }
p g.next, g.next, g.to_a, Thread.current[:x]
