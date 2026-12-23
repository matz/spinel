# Struct.new: a NUL byte in the class name, an unknown keyword and a frozen
# subclass of Struct.
def raised
  yield
  puts "no error"
rescue NameError, ArgumentError, FrozenError => e
  puts "#{e.class}: #{e.message.tr("\0", "0")}"
end

raised { Struct.new("A\0B", :a) }
raised { Object.const_set("A\0B", 1) }
p Struct.const_defined?(:A, false), Object.const_defined?(:A, false)
raised { Struct.new("Kn", :a, foo: 1) }
raised { Struct.new(:a, foo: 1, bar: 2) }
raised { Struct.new(:a, keyword_init: true, "x" => 2) }
p Struct.const_defined?(:Kn, false), Struct.new(:a, keyword_init: true).new(a: 1).a

class Sealed < Struct; end
Sealed.freeze
raised { Sealed.new("Q", :a) }
p Sealed.const_defined?(:Q, false), Sealed.new(:a).new(1).a

# a key that is not a Symbol is unknown, and its == does not run
class AnyKey
  def ==(other) = true
  def inspect = "any"
end
raised { Struct.new(:a, AnyKey.new => 1) }
raised { Struct.new(:a, keyword_init: true, AnyKey.new => 1) }
raised { Object.new.clone(AnyKey.new => 1) }
