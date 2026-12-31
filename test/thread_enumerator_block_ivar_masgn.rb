# spinel: gc-stress
# A block that names self just by a multiple assignment to instance variables, or by super, uses self: a Thread's, an
# Enumerator's and a Fiber's take it along, and an instance_eval's keeps its receiver.
class Base
  def greet(x) = "base #{x}"
end

class T < Base
  def thread
    Thread.new { @a, @b = 7, 8 }.join
  end

  def enum = Enumerator.new { |y| @a, @b = 1, 2; y << 3 }.next
  def fiber = Fiber.new { (@a, @b), @c = [5, 6], 7 }.resume
  def rescued
    Thread.new do
      raise "saved"
    rescue => @a
      nil
    end.join
  end

  def greet(x) = Thread.new { super(x) }.value
  def pair = [@a, @b]
end

t = T.new
t.thread
p t.pair
t.enum
p t.pair
t.fiber
p t.pair
t.rescued
p t.pair
p t.greet("x")

class C
  def initialize(v) = @v = v
  def pair = [@v, @a, @b]
end

def fill(i) = [i.to_s * 3, "y#{i}"].map { |s| s + "z" }

def assigned
  x = C.new("first")
  x.instance_eval { x = C.new("second"); fill(3); @a, @b = 5.to_s, 6.to_s }
  p x.pair
end
assigned
