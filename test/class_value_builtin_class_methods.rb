# Class methods and constructors of builtin classes, called on a variable
# that holds the class, alone and beside a program class with the method.
class Job
  attr_reader :value
  def initialize(n = 1) = @value = block_given? ? yield(n) : n
  def self.rand(n) = "job #{n}"
  def self.compile(s) = "job #{s}"
  def self.at(t, in: nil) = "at #{t}"
  def rect(a, b) = [a, b]
  def bytes(n) = "x" * n
end

def attempt
  p yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

def held_rand1(k) = k.rand(1)
def held_compile(k) = k.compile("a+")
def held_rect(k) = k.rect(1, 2)
def held_bytes(k) = k.bytes(2).size
def held_at(k) = k.at(5, in: "UTC")
p held_rand1(Random), held_rand1(Job)
p held_compile(Regexp), held_compile(Job)
p held_rect(Complex), held_rect(Job.new)
p held_bytes(Random), held_bytes(Job.new), held_bytes(Random.new(1))
p held_at(Time).to_i, held_at(Job)

class Holder
  def initialize(k) = @k = k
  def set(k) = @k = k
  def at = @k.at(0)
end
h = Holder.new([5])
p h.at
h.set(Time)
p h.at.to_i
$k = Time
p $k.at(3, in: "+09:00").hour

r = ARGV.empty? ? Regexp : Job
p r.new("a", "ix"), r.new("a", Regexp::MULTILINE), r.new(/b/x)
attempt { r.new }
attempt { r.new(1) }
c = ARGV.empty? ? Random : String
p c.new_seed.class, c.srand(3).class, c.rand(1.0).class
attempt { c.rand(1, 2) }
s = ARGV.empty? ? String : Random
attempt { s.srand(1) }
attempt { s.new_seed }
attempt { Complex.polar }

# Thread and Fiber take the block, which shares the locals it writes
def build(k, &b) = k.new(&b)
t = ARGV.empty? ? Thread : Job
f = ARGV.empty? ? Fiber : Job
n = 0
t.new { n += 1 }.join
p n
p t.new(1, 2) { |a, b| [a, b] }.value
p t.new(1, k: 2) { |a, k:| [a, k] }.value
p [1, 2, 3].map { |i| t.new(i) { |j| j * 10 } }.map(&:value)
p build(Thread) { 5 }.value, build(Fiber) { 6 }.resume
g = f.new { |a, b| n += Fiber.yield(a + b); n * 2 }
p g.resume(1, 2), g.resume(5), n
p f.new(storage: { a: 1 }) { Fiber[:a] }.resume
attempt { t.new }
attempt { f.new }
e = [Enumerator, 1][ARGV.size].new { |y| n += 1; y << n }
p e.to_a, n

# a call that does not fit raises where it runs, in a program that never runs it too
def held_misfit(k, run) = run ? k.compile("a", timeout: 1.0) : 3
p held_misfit(Regexp, false)
def held_raise
  yield.inspect
rescue ArgumentError, TypeError, NoMethodError => e
  "#{e.class}: #{e.message}"
end
class HeldMisfit
  def initialize(k) = @k = k
  def count = @k.rect(1, 2, 3)
  def none = @k.bytes
  def escape = @k.escape
  def keys = @k.rect(1, k: 2)
end
puts held_raise { HeldMisfit.new(Complex).count }, held_raise { HeldMisfit.new(Random).none }
puts held_raise { HeldMisfit.new(Regexp).escape }, held_raise { HeldMisfit.new(Complex).keys }
def held_block(k, run) = run ? k.bytes(2) { 1 } : 4
p held_block(Random, false)

# a program class beside it, with the method and without it
class HeldRect; def self.rect(a, k: 0) = [a, k]; end
class HeldPlain; end
def held_linear(k) = k.linear_time?("a", timeout: 1)
puts held_raise { HeldMisfit.new(HeldRect).keys }, held_raise { HeldMisfit.new(HeldRect).count }
puts held_raise { held_linear(HeldPlain) }
