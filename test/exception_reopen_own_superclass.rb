# A builtin exception reopened with its own superclass written
class StandardError < Exception
  def level = 1
end
class IndexError < StandardError
  def level = super + 1
end
class KeyError < ::IndexError
  attr_accessor :tag
  def level = super + 1
  def self.made(x) = new("made #{x}")
end
class KeyError < (IndexError)
  def again = "again " + message
end
class LoadError < ScriptError
  def hint = "hint " + message
end
class NoMemoryError < Exception
  def hint = 0
end

e = KeyError.new("k")
e.tag = 5
p e.level, e.again, e.tag, KeyError.made(2).message
begin
  {a: 1}.fetch(:b)
rescue KeyError => x
  p x.level, x.again, x.key
end
begin
  raise ArgumentError, "a"
rescue => x
  p x.level, x.class
end
class Mine < KeyError
  def level = super * 10
end
begin
  raise Mine.new("m")
rescue IndexError => x
  p x.level, x.again, Mine.superclass
end
p KeyError.superclass, StandardError.superclass, KeyError <= StandardError
p LoadError.superclass, LoadError.new("x").hint, LoadError.new("x").is_a?(ScriptError)
class Sub < LoadError; end
p Sub.superclass.superclass, Sub.ancestors.include?(ScriptError), NoMemoryError.superclass
p NoMemoryError.new("x").hint, [KeyError.new("q"), 1].map { |v| v.respond_to?(:again) }

module Box
  class KeyError < StandardError   # a class of its own
    def kind = :box
  end
end
p Box::KeyError.new("b").kind, KeyError.new("b").respond_to?(:kind), Box::KeyError.superclass
