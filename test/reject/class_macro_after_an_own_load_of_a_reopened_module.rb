# A load in a method of a reopened builtin class that defines load too:
# Kernel is a Module, and Kernel.load_file runs Kernel's module function
# load, which loads the file (CRuby: [:body_b, :title_a]); refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Module
  def load(s) = s.size
  def load_file(path) = load(path)
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.declare(n) = (Kernel.load_file(File.join(__dir__, "class_macro_after_a_file_load_in_a_method_lib/flip.rb")) if n == :body)
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
