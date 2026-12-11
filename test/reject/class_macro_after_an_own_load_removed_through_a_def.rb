# The class defines load, but a subclass removes its own load through
# the def's value, `remove_method(def load(f) = f)`, and also the class's:
# the call on self then runs Kernel#load, which loads the file (CRuby:
# [:body_b, :title_a]); refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Coder
  def load(s) = s.size
  def load_file(path) = load(path)
end
class Sub < Coder
  remove_method(def load(f) = f)
end
class Coder
  remove_method(def load(f) = f)
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = (Sub.new.load_file(File.join(__dir__, "class_macro_after_a_file_load_in_a_method_lib/flip.rb")) if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
