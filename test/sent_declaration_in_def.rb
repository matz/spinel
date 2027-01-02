# A declaration sent by its literal name from a method, for the class whose
# body calls the method.
def try = (yield rescue "#{$!.class}: #{$!.message}")

def top_attr = __send__(:attr_accessor, :v)
def top_attr_named(n) = send(:attr_accessor, n)
def top_alias = self.send(:alias_method, :other, :one)

class Top
  def one = 1
  top_attr
  top_attr_named :w
  top_alias
end

t = Top.new
t.v = 2
t.w = "w"
p t.v, t.w, t.other
p try { top_attr }

module Mixed
  def mixed = :mixed
end

class Own
  def z = 1
  def self.attr(n) = __send__(:attr_reader, n)
  def self.meth(n, v) = __send__(:define_method, n) { v }
  def self.mix = send(:include, Mixed)
  def self.hide = send(:private, :z)
  def initialize = @r = 5
  attr :r
  meth(:five, 5)
  mix
  hide
end

p Own.new.r, Own.new.five, Own.new.mixed
p try { Own.new.z }

module Macros
  def add(n) = send(:attr_writer, n)
  def guard = __send__(:protected, :z)
end

class Extended
  extend Macros
  def z = 1
  add :q
  guard
end

p((Extended.new.q = 3))
p try { Extended.new.z }
