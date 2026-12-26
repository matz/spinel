# Comparable included in Object stands behind every class of the program, so
# a superclass's operators still come first.
class Object
  include Comparable
end

class Base
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = @n <=> o.n
  def <(o) = :base_lt
end

class Kid < Base
  include Comparable
end

p Kid.new(1) < Kid.new(2)
p Kid.new(1) > Kid.new(2)
