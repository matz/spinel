# A program's own define_method is given the String a Class.new block interpolates from an outer literal, not a Symbol.
class Sink
  def self.define_method(name) = p(name)
end
prefix = "get"
Class.new { Sink.define_method("#{prefix}_x") }
Module.new { Sink.define_method("#{prefix}_y") }
name = :define_method
Named = Class.new do
  define_method(name) { |arg| p(arg) }
end
Class.new { Named.new.define_method("#{prefix}_z") }
