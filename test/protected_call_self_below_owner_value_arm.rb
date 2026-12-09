# A protected yielding method of a subclass, called from a superclass's method
# where the call's value is used and the receiver is an IO::Buffer or an
# instance of the subclass: the call raises NoMethodError only for the
# subclass's instance with a self that is no instance of the subclass, and
# the IO::Buffer's each_byte runs for any self.
class Base
  def peek(o) = o&.each_byte { |b| b }
end

class Lazy < Base
  def initialize = (@seen = [])
  def show = @seen

  protected
  def each_byte
    @seen << yield(1)
    self
  end
end

[Base.new, Lazy.new].each do |s|
  [Lazy.new, IO::Buffer.for("ab")].each do |o|
    r = begin
      v = s.peek(o)
      v.is_a?(Lazy) ? [:lazy, v.show] : v.class
    rescue NoMethodError => e
      e.class
    end
    puts "#{s.class} #{o.class}: #{r.inspect}"
  end
end
