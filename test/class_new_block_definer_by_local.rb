# A method a local names define_method is given the String a Class.new block interpolates, not a Symbol.
name = :define_method
Mixin = Module.new do
  define_method(name) { |arg| p arg }
end
prefix = "get"
Class.new do
  extend Mixin
  define_method("#{prefix}_x") {}
end
