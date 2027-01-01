# remove_method of a method over Enumerable's or Comparable's uncovers the module's, in a program that captures other
# methods, lists a class's inherited ones or has an `owner` of its own.
class S0
  include Enumerable
  def each; yield 1; yield 2; end
  def sum = 9
  def max = 7
end
class S0
  remove_method :sum
end
p S0.instance_methods.include?(:sum), S0.new.sum, S0.new.methods.include?(:sum)
class S1
  include Enumerable
  def each; yield 1; yield 2; end
  def sum = 9
  def max = 7
end
class S1
  remove_method :sum
end
p S1.instance_method(:max).owner, S1.new.method(:max).owner, S1.new.sum
class S2
  include Enumerable
  def each; yield 1; yield 2; end
  def sum = 9
  def max = 7
end
class S2
  remove_method :sum
end
p S2.method_defined?(:max, false), S2.new.sum
class Dog3
  attr_reader :owner
  def initialize(o) = @owner = o
end
class S3
  include Enumerable
  def each; yield 1; yield 2; end
  def sum = 9
  def max = 7
end
class S3
  remove_method :sum
end
p Dog3.new(:bob).owner, S3.new.sum
class V4
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def >(o) = :own
end
p V4.new(1) > V4.new(2)
class V4
  remove_method :>
end
p V4.new(1) > V4.new(2), V4.new(3) > V4.new(2)
puts [1].map(&method(:Integer)).sum
class A7
  include Enumerable
  def each; yield 1; yield 2; end
  def sum = 9
end
class T7 < A7
  def sum = 5
end
class T7
  remove_method :sum
end
p T7.new.sum, A7.new.sum
class A7
  remove_method :sum
end
p T7.new.sum, A7.new.sum
