# block_given? and yield in the block of Fiber.new, Thread.new or Enumerator.new ask
# about the enclosing method's block
def fib(&b) = Fiber.new { block_given? }.resume
def fibn = Fiber.new { block_given? }.resume
def thr(&b) = Thread.new { block_given? }.value
def thrn = Thread.new { block_given? }.value
def lam(&b) = lambda { block_given? }.call
def lamn = lambda { block_given? }.call
def prc(&b) = proc { block_given? }.call
def arr(&b) = [1].map { block_given? }
def en(&b) = Enumerator.new { |y| y << block_given? }.to_a
def enn = Enumerator.new { |y| y << block_given? }.to_a
def lz(&b) = Hash.new { |h, k| block_given? }[1]
def nst(&b) = Fiber.new { [1].map { block_given? } }.resume
def yl = Fiber.new { block_given? ? yield : :none }.resume
def df(&b) = Fiber.new { defined?(yield) }.resume
%i[fib fibn thr thrn lam lamn prc arr en enn lz nst yl df].each { |m| puts "#{m}: #{send(m).inspect} #{send(m) { 1 }.inspect}" }
class C
  def self.f(&b) = Fiber.new { block_given? }.resume
  def self.g(*a, **k, &b) = Fiber.new { block_given? ? b.call : :n }.resume
  def i(&b) = Fiber.new { block_given? }.resume
end
p C.f, C.f { }, C.g, C.g { 2 }, C.new.i, C.new.i { }
def ea = Enumerator.new { |y| y << yield }
p ea { 5 }.to_a
def eb = Enumerator.new { |y| y << (block_given? ? yield(2) : :no) }
p eb.to_a, eb { |x| x * 2 }.to_a
def ec(&b) = Enumerator.new { |y| b ? b.call(y) : y << 0 }
p ec.to_a, ec { |y| y << 9 }.to_a
def ed(n) = Enumerator.new(n) { |y| n.times { |i| y << (block_given? ? yield(i) : i) } }
p ed(2).size, ed(2).to_a, ed(2) { |i| -i }.to_a
