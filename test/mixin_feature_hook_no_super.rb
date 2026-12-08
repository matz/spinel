# A feature hook with no super: the module is not mixed in, and the included, prepended or
# extended hook still runs.

module Plain
  def self.append_features(base)
    puts "append_features #{base}"
  end
  def self.included(base) = puts("included #{base}")
  def foo = :foo
end
class PA
  include Plain
end
p PA.include?(Plain), PA.new.respond_to?(:foo)
p PA.ancestors.include?(Plain)

module Counted
  def self.extend_object(base)
    puts "extend_object #{base}"
    super
  end
  def self.extended(base) = puts("extended #{base}")
  def make = new
end
module Refused
  def self.extend_object(base)
    puts "refused #{base}"
  end
  def gone = :gone
end
class A
  extend Counted
  extend Refused
end
p A.make.class
p A.respond_to?(:gone)

module Loud
  def self.prepend_features(base)
    puts "prepend #{base}"
    super if base.name == "LA"
  end
  def hi = "loud " + super
end
class LA; def hi = "a"; prepend Loud; end
class LB; def hi = "b"; prepend Loud; end
p LA.new.hi, LB.new.hi
