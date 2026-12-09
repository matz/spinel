# A Proc made through a Method of to_proc runs boom, not a method named
# to_proc (CRuby: [:body_b, :title_a]); refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Box
  def boom(*) = (Base.define_singleton_method(:sfx) { "b" }; 1)
end
PR = :boom.method(:to_proc).call
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = (PR.call(Box.new) if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
