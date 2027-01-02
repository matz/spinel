# A block call on a value of several classes, whose method comes to one of the classes further down: by an include, a
# class_eval, an alias, and a reopening of Object.
class A
  def initialize(n) = @n = n
  attr_reader :n
  def run
    yield @n
    :ran
  end
end

class B
  def each_twice
    yield 1
    yield 2
    self
  end

  def each_part
    yield "b"
  end

  def start(&b) = b.call(2)
  def both = yield(:b)
end

def twice(x)
  r = x.each_twice { |v| p v }
  r.class
end

def parts(x)
  out = []
  r = x.each_part { |v| out << v }
  p r
  out
end

def start_of(x) = x.start { |v| p v; v }
def both_of(x) = x.both { |v| [v, v] }
def missing(x)
  yield x
rescue NoMethodError => e
  puts e.message
end

missing(A.new(0)) { |x| twice(x) }
missing(A.new(0)) { |x| parts(x) }
missing(A.new(0)) { |x| start_of(x) }
missing(A.new(0)) { |x| both_of(x) }
p twice(B.new), parts(B.new), start_of(B.new), both_of(B.new)

module Twice
  def each_twice
    yield n
    yield n * 2
    :twice
  end
end

class A
  include Twice
  alias_method :start, :run
end
A.class_eval "def each_part; yield @n; yield @n + 1; 7; end"

class Object
  def both = yield(:object)
end

[A.new(3), B.new].each do |x|
  p twice(x)
  p parts(x)
  p start_of(x)
  p both_of(x)
end
