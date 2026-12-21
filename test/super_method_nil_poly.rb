class Base
  def read = 1
end
class Child < Base
  def read = 2
end
class Leaf < Child
  def read = 3
end

# The optimizer can combine these lookups. Only the last may return nil.
value = Base.new
value = 0 if ARGV.size > 99
p((value.method(:read).super_method.super_method rescue $!.class))
