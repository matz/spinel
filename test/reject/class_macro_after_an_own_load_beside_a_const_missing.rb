# `Comparable` is not found from a BasicObject's scope, and const_missing hands
# Kernel back, whose load stands ahead of the class's; refused.
class Sub < BasicObject
  def self.const_missing(name) = ::Kernel
  prepend Comparable
  def load(s) = s.size
  def load_file(path) = load(path)
end
module Macros
  def attribute(name) = (declare(name); define_method("#{name}_#{sfx}") { name.to_s })
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(name) = Sub.new.load_file("./none.rb")
  attribute :title
  attribute :body
end
