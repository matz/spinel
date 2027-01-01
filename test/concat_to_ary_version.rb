# The first call uses the original Array result even when a child
# inherits the later version, whose result needs boxing.
class Parts
  def to_ary = [1]
end
class Child < Parts; end

p Child.new.class
parts = Parts.new
p [0].concat(parts, [3])
class Parts
  def to_ary = ARGV.empty? ? [2] : false
end
p [0].concat(parts, [3])

# A direct call through an alias hands the method its called name.
class Aliased
  def values = [__callee__ == :to_ary ? 1 : -1]
  alias to_ary values
end
p [0].concat(Aliased.new, Aliased.new)

# A nilable Integer must be boxed as the selected method returns it.
class Bad
  def to_ary = ARGV.empty? ? nil : 1
end
begin
  p [4].concat(([0].concat(Bad.new, [3]); [1]), [2])
rescue TypeError => e
  p e.message
end
class Bad
  def to_ary = 1
end

class Yielding
  def to_ary = (yield if block_given?; ARGV.empty? ? nil : 1)
end
begin
  [0].concat(Yielding.new, [3])
rescue TypeError => e
  p e.message
end

# An absent method raises a different error from a nil result.
class Source
  def to_ary = [1]
  def append
    p [0].concat(self, [3])
  rescue TypeError => e
    p e.message
  end
end
class Derived < Source; end
v = Derived.new
v.append
class Source
  remove_method :to_ary
end
v.append
class Source
  def to_ary = [2]
end
v.append
