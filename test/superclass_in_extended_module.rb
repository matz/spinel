# `superclass` on self in a module's method, beside classes below an anonymous one which the module never reaches
module ClassMethods
  def from(m)
    superclass && superclass.respond_to?(m, true)
  end
  def chain = [superclass, ancestors.include?(Base)]
end

module Hooked
  def self.included(base) = base.extend(ClassMethods)
end

class Base
  include Hooked
  def self.name_of = :name
end
class B < Base; end
class C < B
  def self.only = 1
end

module Other
  def up = superclass
end
class D
  extend Other
end
class E < D; end

class Command < Struct.new(:name); end
class Anon < Class.new(RuntimeError); end

p Base.from(:name_of), B.from(:name_of), C.from(:only), C.from(:name_of)
p B.chain, C.chain
p D.up, E.up
p Command.new("x").name, Anon.new.class
