# A splat of a value that may hold another type calls to_a through the
# program's method_missing when the object's class has no to_a, as the
# typed splat does; a non-Array answer is CRuby's TypeError.
class Proxy
  def method_missing(name, *args)
    return [7] if name == :to_a
    super
  end
end
x = Proxy.new
x = "s" if ARGV.size > 99
p [*x]

class Invalid
  def method_missing(name, *args) = 5
end
y = Invalid.new
y = "s" if ARGV.size > 99
begin
  p [*y]
rescue TypeError => e
  p e.message
end

class Quiet
  def method_missing(name) = nil
end
z = Quiet.new
z = "s" if ARGV.size > 99
p [*z].size

class Sup
  def method_missing(name, *args)
    return 1 if name == :foo
    super
  end
end
w = Sup.new
w = "s" if ARGV.size > 99
p [*w].size
p w.foo
