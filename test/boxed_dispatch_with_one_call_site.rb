# The dispatch of a call on a value of several classes, where the call is the
# only one of its kind in the program: in a loop, in a method with a rescue,
# in a method that calls itself, with a block, and on a value that has no
# such method.
class Oak
  def initialize(n) = @n = n
  def advance_the_growing_model(x) = x * 3 + @n
  def risky_step_of_the_model(x) = x.odd? ? raise(ArgumentError, "odd #{x}") : x / 2
  def children_of_this_model = @n > 0 ? [Elm.new(@n - 1), "leaf"] : []
  def each_part_of_the_model = yield("oak#{@n}")
  def describe_the_whole_model(a, b: 1) = "oak #{a} #{b}"
end
class Elm
  def initialize(n) = @n = n
  def advance_the_growing_model(x) = x * 5 - @n
  def risky_step_of_the_model(x) = x > 6 ? raise("big #{x}") : x + 1
  def children_of_this_model = @n > 0 ? [Oak.new(@n - 1), Fig.new] : []
  def each_part_of_the_model = yield("elm#{@n}").to_s * 2
  def describe_the_whole_model(a, b: 2) = "elm #{a} #{b}"
end
class Fig
  def advance_the_growing_model(x) = x + 0.5
  def risky_step_of_the_model(x) = nil
  def children_of_this_model = []
  def each_part_of_the_model = yield(:fig)
  def describe_the_whole_model(a, b: 3) = "fig #{a} #{b}"
end

MODELS = [Oak.new(2), Elm.new(3), Fig.new]

x = 1
9.times { |i| x = MODELS[i % 3].advance_the_growing_model(x).to_i % 1000 }
p x

def step(m, x)
  before = x
  x += 1
  begin
    x = m.risky_step_of_the_model(x)
  rescue ArgumentError => e
    return [before, x, e.message]
  rescue => e
    x = e.message.size
  ensure
    before += 100
  end
  [before, x]
end
MODELS.each { |m| [1, 2, 8].each { |n| p step(m, n) } }

def depth(m)
  return 0 if m.is_a?(String)
  1 + (m.children_of_this_model.map { |c| depth(c) }.max || 0)
end
p depth(MODELS[0]), depth(MODELS[1])

def first_part(list)
  list.each { |m| m.each_part_of_the_model { |q| return q if q == "elm3"; q } }
  nil
end
p first_part(MODELS), first_part([MODELS[2]])

p((MODELS + [nil, 4]).map do |m|
  m.describe_the_whole_model("a#{x}", b: m.class.name)
rescue NoMethodError => e
  e.message
end)
