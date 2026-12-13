# An object with #to_str names an instance variable for instance_variable_get,
# _set and _defined?; a #to_str that answers a non-String is a TypeError, and
# an object without one is not a name.

class N; def to_str = "@a"; end
class B; def to_str = 3; end
class X; end

def t
  yield
rescue => e
  [e.class, e.message.sub(/0x\h+/, "0xX")]
end

o = Object.new
o.instance_variable_set(N.new, 1)
p o.instance_variable_get(N.new), o.instance_variable_defined?(N.new)
p t { o.instance_variable_get(B.new) }
p t { o.instance_variable_get(X.new) }
p t { o.instance_variable_get(3) }
p t { o.instance_variable_set(B.new, 1) }
p t { o.instance_variable_set(X.new, 1) }
p t { o.instance_variable_set(3, 1) }

class W; def initialize; @a = 5; end; end
w = W.new
p w.instance_variable_get(N.new), w.instance_variable_defined?(N.new)
w.instance_variable_set(N.new, 8)
p w.instance_variable_get(:@a)
p [N.new, "@a", :@a].map { |x| w.instance_variable_get(x) }
