# A call whose receiver may only be classes of the program, each with its own method of the name: the
# method's answer is the call's, whatever a builtin of the name answers.
class Unit
  def initialize(n) = @n = n
end

class Forest < Unit
  def step(x) = (x * 31 + @n) & 1048575
  def digits(x) = (x * 7 + @n) & 1023
  def alive? = @n + 1
  def first = "f#{@n}"
  def pop(s) = "#{s}p#{@n}"
  def even? = [@n, 2]
  def include?(x) = x + [@n]
  def fetch(a, b) = a + b.length
  def each_index = @n * 2
  def sum = yield(@n) + 1
end

class Learner < Unit
  def step(x) = (x * 17 + @n) & 1048575
  def digits(x) = (x * 5 + @n) & 1023
  def alive? = @n + 2
  def first = "l#{@n}"
  def pop(s) = "#{s}q#{@n}"
  def even? = [@n, 4]
  def include?(x) = [@n] + x
  def fetch(a, b) = a * b.length
  def each_index = @n * 3
  def sum = yield(@n) + 2
end

class Holder
  def initialize(model) = @model = model
  attr_reader :model
end

[Holder.new(ARGV.empty? ? Forest.new(3) : Learner.new(4)),
 Holder.new(ARGV.empty? ? Learner.new(4) : Forest.new(3))].each do |h|
  x = 1
  5.times { x = h.model.step(x) }
  p x
  d = 1
  5.times { d = h.model.digits(d) }
  p d
  p h.model.alive?
  p h.model.first
  s = "s"
  2.times { s = h.model.pop(s) }
  p s
  p h.model.even?
  a = [1]
  2.times { a = h.model.include?(a) }
  p a
  p h.model.fetch(2, "abc")
  p h.model.each_index
  p(h.model.sum { |v| v * 10 })
end

# beside a class without the method, or a builtin value, the call answers as before
class Bare < Unit
end

def step_of(v) = v.step(5)
[Forest.new(3), Bare.new(1)].each do |v|
  p step_of(v)
rescue NoMethodError => e
  puts e.message
end

def digits_of(v) = v.first
p digits_of(Forest.new(3))
p digits_of([7, 8])

def size_of(v) = v.pop("z")
p size_of(Learner.new(4))
