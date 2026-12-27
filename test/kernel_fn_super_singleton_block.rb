# ...in an object's method, a Class.new body, a define_method, with every kind of parameter.
o = Object.new
def o.puts(*a) = super("sing", *a)
def o.go = puts(4)
o.go
Kn = Class.new do
  def puts(*a) = super("anon", *a)
  def go = puts(5)
end
Kn.new.go
class M
  define_method(:puts) { |*a| super(*a) }
  def go = puts(6)
end
M.new.go
class T
  def puts(*a, **k, &b) = super(*a, **k, &b)
  def go = puts(9, 10)
  def p(*) = super
  def print(...) = super(...)
  def go2 = p(1, 2)
  def go3 = print(1, "\n")
end
T.new.go
T.new.go2
T.new.go3

# a record, a builtin's subclass, an extended class
S = Struct.new(:a) do
  def puts(*x) = super("st", *x, a)
  def go = puts(1)
end
S.new(3).go
class L < Array
  def puts(*x) = super("ar", *x)
  def go = puts(size)
end
L.new([1, 2]).go
class X < StandardError
  def puts(*x) = super("ex", *x)
  def go = puts(message)
end
X.new("m").go
module Ext
  def puts(*x) = super("ext", *x)
end
class CC
  extend Ext
  def self.go = puts(7)
end
CC.go
module MF
  module_function
  def puts(*x) = super("mf", *x)
  def go = puts(1)
end
MF.go
