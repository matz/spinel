# `prepend Comparable` runs the program's prepend_features, which mixes in
# Kernel, whose load stands ahead of the class's; refused.
def Comparable.prepend_features(mod) = Kernel.send(:prepend_features, mod)
class Coder
  def load(s) = s.size
  def load_file(path) = load(path)
end
class Sub < Coder; prepend Comparable; end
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
