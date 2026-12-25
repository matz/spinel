# instance_variable_get and kin: a name that is not allowed is NameError#name as it was passed, a broken byte is
# EncodingError, and a name that is neither a Symbol nor a String is TypeError
class K; def initialize = @a = 1; end
K0 = K.new

def t
  p yield
rescue NameError => e
  p [e.class, e.name, e.message]
rescue StandardError => e
  p [e.class, e.message]
end

[:foo, "bar", "@", "@1", "a b", :"@a b", "@@a", "$a", "", "@\xff".dup, "@a"].each do |n|
  t { K0.instance_variable_get(n) }
  t { K0.instance_variable_set(n, 1) }
  t { K0.instance_variable_defined?(n) }
end
t { K0.remove_instance_variable(["x y", "@a"][0]) }
t { K0.instance_variable_get(1) }
t { K0.instance_variable_set([1, "@a"][0], 2) }

# literal names
t { K0.instance_variable_get("bar") }
t { K0.instance_variable_get(:baz) }
t { K0.instance_variable_defined?("@1") }

# a typed String, and a boxed receiver
def name_of(s) = "@" + s
t { K0.instance_variable_get(name_of("a b")) }
boxed = [K0, 1][0]
["qux", :quux].each { |n| t { boxed.instance_variable_get(n) } }
