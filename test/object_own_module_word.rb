# Object's own attr_reader, alias_method or define_method is every class's: the call in a class's body runs it, and
# declares what its super hands on.
class Object
  def self.attr_reader(*a) = p([:attr, self, a])
  def self.alias_method(a, b)
    p [:alias, self, a, b]
    super
  end
  def self.define_method(n, &b)
    p [:define, self, n]
    super
  end
end
class Foo
  attr_reader :q
  def aa = 1
  alias_method :bb, :aa
  define_method(:x) { 5 }
end
class Bar < Foo
  attr_reader :r
end
class Own
  def self.attr_reader(*a) = super
  attr_reader :t
end
module Mod
  attr_reader :m
  def aa = 2
  alias_method :cc, :aa
end
class Inc
  include Mod
end
p Foo.new.respond_to?(:q), Foo.new.bb, Foo.new.x, Bar.new.respond_to?(:r), Own.new.respond_to?(:t), Inc.new.m, Inc.new.cc
