# Thread.current[:x] is of the running Fiber
def cur(k) = Thread.current[k]
Thread.current[:q] = 1
p Fiber.new { cur(:q) }.resume
Fiber.new { Thread.current[:q] = 2 }.resume
p cur(:q)
a = Fiber.new { Thread.current[:z] = 1; Fiber.yield; cur(:z) }
b = Fiber.new { Thread.current[:z] = 2; Fiber.yield; cur(:z) }
a.resume
b.resume
p [a.resume, b.resume], cur(:z)
p Fiber.new { [Thread.current.key?(:q), Thread.current.keys] }.resume, Thread.current.key?(:q)
Thread.current.thread_variable_set(:tv, 1)
p Fiber.new { Thread.current.thread_variable_get(:tv) }.resume
# an Enumerator: next runs in a fiber of its own, a walk with a block does not
e = Enumerator.new { |y| y << cur(:q); Thread.current[:w] = 9; y << cur(:w) }
p e.next, e.next, cur(:w)
p e.to_a, cur(:w)
Thread.current[:w] = nil
r = []
e.each { |x| r << [x, cur(:q)] }
p r, cur(:w)
p e.map { |x| [x, cur(:q)] }, e.with_index.map { |x, i| [x, i, cur(:q)] }, e.lazy.map { |x| [x, cur(:q)] }.first(2), e.take(1), e.include?(9), e.first
p [1, 2].each_slice(1).map { cur(:q) }, [3].each.next, [1].each_with_index.to_a.map { cur(:q) }
def gen
  return to_enum(:gen) unless block_given?
  yield Thread.current[:q]
end
p gen.next, gen.to_a, gen.each { |x| p x }
# nested, and in a thread
p Fiber.new { Thread.current[:n] = 1; [Fiber.new { cur(:n) }.resume, cur(:n)] }.resume
t = Thread.new { Thread.current[:o] = 3; Fiber.new { Thread.current[:o] = 4 }.resume; [cur(:o), cur(:q)] }
p t.value
f = Fiber.new { 3.times { |i| Thread.current[:big] = "x" * 50 + i.to_s; GC.start }; cur(:big) }
p f.resume.size
