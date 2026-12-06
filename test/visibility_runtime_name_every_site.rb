# A visibility edit by a name the run gives (`private(name)`, `public(name)`,
# `protected(name)`, a send of a visibility the run picks) reaches every
# call of the method from outside, whatever the receiver and whatever
# method the name is: a module's method, an attribute, a reopened builtin's,
# a Struct's, an operator, an index, a yielding method, a `&.`, a `&:name`
# or a public_send, a method declared private that the edit opens, an alias
# made after the edit, and a name read from an expression. A def after the
# edit makes the method anew, and the reflective calls (respond_to?,
# public_method, the listers) answer as the run left the methods.
def attempt
  p yield
rescue NoMethodError, NameError => e
  puts "#{e.class}: #{e.message}"
end

module Shown
  def self.hide(n) = private(n)
  def shown = "shown"
end
module Visibility
  def visibility_of(method) = private_method_defined?(method) ? :private : :public
  def apply(method)
    visibility = visibility_of(method)
    send(visibility, method)
  end
  def hide_all(*names) = names.each { |n| private(n) }
end
class A
  include Shown
  extend Visibility
  def self.hide(n) = private(n)
  def self.guard(n) = protected(n)
  def self.open(n) = public(n)
  attr_accessor :w
  def initialize = @w = 1
  def each_twice
    yield 1
    yield 2
  end
  def +(other) = 42
  def [](i) = i * 2
  def peer(o) = o.prot
  def prot = "prot"
  def again = "again"
  def one = "one"
  def two = "two"
  def three = "three"
  def four = "four"
  private def closed = "closed"
  hide(:again.to_s)
  def again = "again, public"
  hide("one")
  alias one_alias one
  alias_method :one_alias2, :one
  hide_all(:two, "three")
  apply :w
end
class B < A; end
class String
  def self.hide(n) = private(n)
  def shout = upcase + "!"
end
Pt = Struct.new(:x, :y) do
  def self.hide(n) = private(n)
  def norm = x + y
end

a = A.new
attempt { a.shown }
Shown.hide([:shown].first)
attempt { a.shown }
attempt { a.respond_to?(:shown) }
attempt { a.w }
attempt { a.w = 3 }
A.hide([:w=].first)
attempt { a.w = 4 }
A.hide("each_twice".to_sym)
attempt { r = []; a.each_twice { |v| r << v }; r }
A.hide(:+.to_s)
attempt { a + a }
A.hide([:[]].first)
attempt { a[3] }
A.guard(%w[prot].first)
attempt { a.prot }
attempt { a.peer(B.new) }
attempt { a.again }
attempt { [a.one_alias, a.one_alias2] }
attempt { [a.two, a.three] }
attempt { a.closed }
A.open([:closed][0])
attempt { a.closed }
A.hide([:four][0])
attempt { a.four }
attempt { [a, nil].map { |o| o&.four } }
attempt { [a].map(&:four) }
attempt { a.public_send(:four) }
attempt { a.send(:four) }
attempt { a.method(:four).call }
attempt { a.public_method(:four).call }
attempt { A.public_instance_methods(false).sort }
attempt { A.private_instance_methods(false).sort }
attempt { [a.public_methods.include?(:four), a.methods.include?(:closed)] }
String.hide([:shout].first)
attempt { "x".shout }
Pt.hide([:norm].first)
attempt { Pt.new(1, 2).norm }
