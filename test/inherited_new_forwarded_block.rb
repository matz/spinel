# `new(...)` in a class method reached by super_method builds the subclass.
class Base
  attr_reader :v
  def self.make(...) = new(...)
  def initialize(x, &b) = @v = [x, b ? b.call : nil]
end
class Child < Base
  def self.make(...) = :child
end
m = Child.method(:make).super_method
[m.call(1), m.call(2) { 3 }, Base.make(4)].each { |o| puts "#{o.class} #{o.v.inspect}" }
