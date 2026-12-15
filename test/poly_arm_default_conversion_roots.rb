# spinel: gc-stress
# A default can be a plain read and still allocate when the callee takes
# its Range boxed. Keep each box alive while the other one is built.
class Bounds
  def initialize
    @left = 1..3
    @right = 7..9
  end

  #: (?untyped, ?untyped) -> untyped
  def bounds(a = @left, b = @right) = [a.inspect, b.inspect]

  #: (Integer, ?untyped, ?untyped) -> untyped
  def pair(i, a = @left, b = @right) = [i, a.inspect, b.inspect]

  #: (Integer, ?a: untyped, ?b: untyped) -> untyped
  def named(i, a: @left, b: @right) = [i, a.inspect, b.inspect]
end

class Empty
  def bounds(a = nil, b = nil) = []
  def pair(i, a = nil, b = nil) = [i]
  def named(i, a: nil, b: nil) = [i]
end

[Bounds.new, Empty.new].each do |obj|
  p obj.bounds
  p obj.pair(1)
  p obj.named(2)
end
