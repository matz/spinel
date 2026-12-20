# An unrelated method of the same name must not take over this call.
class Other
  def bind_call(x) = :other
end
class A
  def m(x) = [:a, x]
end
class B < A
end
def argument
  puts "argument"
  42
end
def call(k)
  p k.instance_method(:m).bind_call(B.new, argument)
rescue NameError => e
  p e.name, e.receiver
end
k = ARGV.empty? ? B : A
call(k)
class B
  def m(x) = [:b, x]
end
call(k)
class B
  remove_method :m
end
call(k)
class B
  undef_method :m
end
call(k)
call(A)

# A different arm at a changing site can be a generated accessor.
class Reader
  attr_reader :value
  def initialize = @value = 7
end
class Versioned < Reader
  def value = 10
end
def read(k, obj)
  p k.instance_method(:value).bind_call(obj)
end
read(Reader, Reader.new)
read(Versioned, Versioned.new)
class Versioned
  def value = 42
end
read(Reader, Reader.new)
read(Versioned, Versioned.new)
