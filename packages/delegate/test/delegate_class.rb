require "delegate"
# class X < DelegateClass(Y): a Delegator subclass of Y's delegating methods,
# which the compiler writes out. Y's chain as the program writes it (its
# superclass's methods, an included module's, attrs, a protected one),
# `super` from X into a delegating method, the lists that name them, a
# private method left to method_missing (NoMethodError), __setobj__, and a
# builtin Y's methods the program calls.
module Greet
  def hello(n = "you") = "hello #{n}"
end
class Base
  def base_m = :base
end
class Target < Base
  include Greet
  attr_accessor :size
  def initialize = (@size = 3)
  def each = [1, 2, 3].each { |x| yield x * size }
  def cmp(o) = o.secret
  def secret = 42
  protected :secret
  private def hidden = :no
end
class Wrap < DelegateClass(Target)
  def initialize(t) = super(t)
  def hello(n) = super(n).upcase
end
w = Wrap.new(Target.new)
p w.base_m, w.hello("bob"), w.size
w.size = 5
w.each { |x| print x, " " }
puts
p w.cmp(Target.new)
p Wrap.instance_methods.include?(:each), Wrap.public_instance_methods.include?(:secret), Wrap.protected_instance_methods.include?(:secret)
p Wrap.instance_methods.include?(:hidden)
begin
  w.hidden
rescue NoMethodError
  puts "NoMethodError"
end
w.__setobj__(Target.new)
p w.size, w.__getobj__.class
class Counts < DelegateClass(Hash)
  def total = values.sum
end
h = Counts.new({ a: 1, b: 2 })
h[:c] = 4
p h.total, h.keys, h.size, h.fetch(:a)
p h.map { |k, v| [k, v * 2] }.to_h
