# A send by a run-time name that another class answers (a builtin's
# `size`, a program method `foo`) reaches method_missing of a receiver
# whose class lacks it, as CRuby's dispatch does.
class D
  def method_missing(m, *a) = "mm #{m} #{a.inspect}"
  def respond_to_missing?(m, priv = false) = true
end

class A
  def foo = "A#foo"
end

def call(o, m) = o.send(m)
def pcall(o, m) = o.public_send(m)
def call1(o, m, x) = o.send(m, x)

p call(D.new, :upcase)
p call(D.new, :size)
p call(D.new, :length)
p call(D.new, :foo)
p call(A.new, :foo)
p pcall(D.new, :size)
p pcall(D.new, :foo)
p pcall(A.new, :foo)
p call1(D.new, :push, 1)
p call(D.new, :to_s).start_with?("#<D")

class Deleg
  def initialize(t) = @t = t
  def method_missing(m, *args, &block) = @t.__send__(m, *args, &block)
  def respond_to_missing?(m, priv = false) = true
end

class Object
  def try_it(*args, &block) = public_send(*args, &block)
end

p Deleg.new("hello").try_it(:size)
p Deleg.new("hello").try_it(:upcase)
p Deleg.new([1, 2, 3]).try_it(:length)

# a name only an Array answers, with a format no String: method_missing,
# NoMethodError on a value of no pack, TypeError on an Array
def call_fmt(o, m) = o.send(m, 1)
p call_fmt(D.new, :pack)
p((call_fmt(1, :pack) rescue $!.class))
p((call_fmt([65], :pack) rescue $!.class))
