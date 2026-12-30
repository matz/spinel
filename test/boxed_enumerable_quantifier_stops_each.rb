# any?, all?, none? and one? without a block, with and without a pattern, on
# a program's Enumerable in a variable that holds other collections too: its
# each runs only as far as the answer needs, a step of several values is one
# element, and an ensure in the each runs before the answer
class Src
  include Enumerable
  attr_reader :log
  def initialize(*v)
    @v = v
    @log = []
  end
  def each
    @v.each do |x|
      @log << x
      raise "read too far" if x == :far
      yield(*x)
    end
    self
  end
end

class Closing < Src
  def each
    super
  ensure
    @log << :closed
  end
end

class Forever
  include Enumerable
  def each
    n = 0
    loop { yield n += 1 }
  end
end

class Own
  include Enumerable
  def each = yield(nil)
  def any? = :own
end

def show(label, t)
  r = begin
    yield t
  rescue => e
    [e.class, e.message]
  end
  puts "#{label}: #{r.inspect} #{t.log if t.is_a?(Src)}"
end

def list
  [[nil, 2], [], { a: 1 }, 1..3, Src.new(nil, 2, 3), Src.new(1, nil, 3), Src.new, Src.new([nil, nil], 4),
   Src.new([], 5), Src.new([1, 2], [3, 4]), Src.new(1, 2, :far), Src.new(nil, :far), Closing.new(1, 2, 3),
   Closing.new(nil, 2, 3), Closing.new, Own.new, Enumerator.new { |y| y << nil; y << 1; y << 2 }]
end

list.each_with_index do |s, i|
  show("any? #{i}", s) { |t| t.any? }
end
list.each_with_index do |s, i|
  show("all? #{i}", s) { |t| t.all? }
end
list.each_with_index do |s, i|
  show("none? #{i}", s) { |t| t.none? }
end
list.each_with_index do |s, i|
  show("one? #{i}", s) { |t| t.one? }
end
list.each_with_index do |s, i|
  next if s.is_a?(Own)
  show("any?(2) #{i}", s) { |t| t.any?(2) }
end
list.each_with_index do |s, i|
  show("all?(Integer) #{i}", s) { |t| t.all?(Integer) }
end
list.each_with_index do |s, i|
  show("none?(1..2) #{i}", s) { |t| t.none?(1..2) }
end
list.each_with_index do |s, i|
  show("one?(Array) #{i}", s) { |t| t.one?(Array) }
end

[[3, 4], Forever.new].each do |t|
  p t.any?, t.none?, t.one?, t.any?(3), t.all?(1..5), t.none?(Integer), t.one?(Integer)
end

def sent(t, m, *a) = t.__send__(m, *a)
[[3, 4], Forever.new].each do |t|
  p sent(t, :any?), sent(t, :none?), sent(t, :any?, 3), sent(t, :all?, 1..5)
end
p [[3, 4], Forever.new].map(&:any?)
