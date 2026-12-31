# A call with a block on self, of a method that only subclasses define and that yields, runs the method of self's
# class. The class itself has none: NoMethodError where the call runs, as in a class that includes the same module and
# has no subclass with the method.
module Shared
  def level=(l)
    @level = l
    terminal? || each { |s| s.level = l + 1 }
  end
  def level = @level
end
class Base
  include Shared
  def terminal? = true
end
class Quant
  include Shared
  def terminal? = true
end
class Sub < Base
  include Enumerable
  def initialize(*k) = @k = k
  def terminal? = false
  %w[at each first].each do |m|
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      def #{m}(*args, &block)
        @k.#{m}(*args, &block)
      end
    RUBY
  end
end
q = Quant.new
q.level = 4
p q.level
b = Base.new
s = Sub.new(b, Sub.new(Base.new))
s.level = 1
p b.level
s.each { |x| p x.level }
p s.map(&:level)
class Quant
  def terminal? = false
end
begin
  q.level = 5
rescue NoMethodError => e
  puts e.message
end
