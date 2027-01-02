# A call that a guard keeps from a method not yet defined raises nothing ahead of the reopening that adds the method,
# and runs the method after it. Each added method notes its name in RAN.
RAN = []
class Log
  def put(x)
    x.flush_it if x.respond_to?(:flush_it)
    puts "put #{x.inspect}"
  end
end

def listed(x)
  x.settle if x.methods.include?(:settle)
  p x
end

def public_listed(x)
  x.publish if x.public_methods.include?(:publish)
  p x
end

def named(x) = x.respond_to?("weigh", true) ? x.weigh : 1
ASKED = ->(x) { defined?(x.rest_it) ? x.rest_it : x }

def all
  log = Log.new
  [[1], { a: 1 }, "s", nil, :y, 1..2, 2.5, 3].each { |x| log.put(x) }
  log.put("t")
  listed("a")
  listed(4)
  public_listed([1])
  p named(2.5)
  p ASKED.call("b"), ASKED.call(5)
end

# The same method in a class and in one ahead of it.
def tidy(x) = x.tidy_it
def order(x) = x.tidy_s
def fault(x) = x.tidy_e.message

class Numeric
  def tidy_it = (RAN << "Numeric#tidy_it"; self)
end
module Comparable
  def tidy_s = (RAN << "Comparable#tidy_s"; self)
end
class StandardError
  def tidy_e = (RAN << "StandardError#tidy_e"; self)
end

all
p tidy(4), order("s"), fault(ArgumentError.new("m"))

class Integer
  def flush_it = (RAN << "Integer#flush_it"; self)
  def tidy_it = (RAN << "Integer#tidy_it"; self)
  def rest_it = (RAN << "Integer#rest_it"; self)
end
class String
  def tidy_s = (RAN << "String#tidy_s"; self)
  def flush_it = (RAN << "String#flush_it"; self)
  def settle = (RAN << "String#settle"; self)
  def rest_it = (RAN << "String#rest_it"; self)
end
class ArgumentError
  def tidy_e = (RAN << "ArgumentError#tidy_e"; self)
end
class Array
  def flush_it = (RAN << "Array#flush_it"; self)
  def publish = (RAN << "Array#publish"; self)
end
class Hash
  def flush_it = (RAN << "Hash#flush_it"; self)
end
class NilClass
  def flush_it = (RAN << "NilClass#flush_it"; self)
end
class Symbol
  def flush_it = (RAN << "Symbol#flush_it"; self)
end
class Range
  def flush_it = (RAN << "Range#flush_it"; self)
end
class Numeric
  def settle = (RAN << "Numeric#settle"; self)
end
class Float
  def flush_it = (RAN << "Float#flush_it"; self)
  def weigh = (RAN << "Float#weigh"; 1)
end

RAN.clear
all
p tidy(4), order("s"), fault(ArgumentError.new("m"))
puts RAN
