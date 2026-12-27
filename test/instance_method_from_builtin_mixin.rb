# A class's instance_method finds what Enumerable or Comparable gives it.
class Words
  include Enumerable
  def initialize(*w) = @w = w
  def each
    @w.each { |x| yield x }
  end
end
class More < Words
  def each
    yield "z"
    yield "y"
  end
end

um = Words.instance_method(:sort)
p um.bind(Words.new("b", "a")).call
p um.bind(More.new("b", "a")).call
p um.owner, um.name, um.arity
p Words.instance_method(:map).bind(Words.new("b", "a")).call { |x| x * 2 }
p Words.instance_method(:include?).bind_call(Words.new("b"), "b")
p More.instance_method(:sort).owner
begin
  um.bind([3])
rescue TypeError => e
  puts e.message
end
k = Words
p k.instance_method(:first).bind(Words.new("c", "d")).call

class Size
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(other) = v <=> other.v
end
p Size.instance_method(:clamp).bind(Size.new(1)).call(Size.new(2), Size.new(3)).v
p Size.instance_method(:between?).bind(Size.new(2)).call(Size.new(1), Size.new(3))
p Size.instance_method(:==).owner, Size.instance_method(:==).bind(Size.new(2)).call(Size.new(2))
