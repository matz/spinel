# A class-body macro calls a method of the class whose one branch, taken
# on the macro's second argument only, redefines the class method the
# macro then reads for the name it defines. The run leaves the call as
# written ahead of its define_method, and the name it made read the old
# method (CRuby: [:body_b, :title_a]); refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n)
    Base.define_singleton_method(:sfx) { "b" } if n == :body
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
