# A Method that answers by method_missing hands it the captured name, and a
# forwarding send in that method_missing reaches the method of the name.
class Real
  def greet = :hi
  def part = :part
end
class Forward
  def initialize(o) = @o = o
  def respond_to_missing?(n, all = false) = @o.respond_to?(n, all)
  def method_missing(n, *) = @o.send(n)
end

forward = Forward.new(Real.new)
[forward, Real.new].each { |x| p x.method(:greet).call }
[forward, Real.new].each { |x| p x.public_method("part").call }
