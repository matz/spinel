def map = 42

def ask(klass, name)
  p klass.method_defined?(name, false), klass.method_defined?(name)
  p klass.private_method_defined?(name, false), klass.private_method_defined?(name)
end

ask(Array, :map)
ask(String, :puts)
ask(Hash, :each_slice)
ask(Complex, :floor)
ask(Comparable, :inspect)
ask(BasicObject, :initialize)
Rows = Array
name = "map"
p Rows.public_method_defined?(name, false), ::Array.method_defined?(name)
p String.private_method_defined?("pu" + "ts")
p String.method_defined?(name)
p Array.method_defined?("map" + "\0more")
p Array.method_defined?(("map" + "\0more").to_sym)
k = Object.const_get("Array".dup)
p k.public_method_defined?(:map), k.private_method_defined?(:map)
p BasicObject.private_method_defined?(name)
begin
  p Array.method_defined?(ARGV.empty? ? nil : "map")
rescue TypeError => error
  p error.message
end

def clone = nil
p Kernel.method_defined?("clone".dup, false)
