# A remove_method uncovers Enumerable's or Comparable's method in a program that asks method_defined? too.
class S
  include Enumerable
  def each; yield 1; yield 2; end
  def sum = 9
  def first = 8
end
p S.method_defined?(:sum), S.new.sum
class S
  remove_method :sum
end
p S.method_defined?(:sum), S.new.sum, S.public_method_defined?(:sum), S.private_method_defined?(:sum), S.new.respond_to?(:sum), S.new.first
class T
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def clamp(a, b) = :own
end
p T.new(1).clamp(T.new(2), T.new(3))
class T; remove_method :clamp; end
p T.method_defined?(:clamp), T.new(1).clamp(T.new(2), T.new(3)).v
