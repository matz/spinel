# An alias of a method a reopened exception class above gives by an alias, or
# with a default its own constant names, is that method with its parameters.
DEFAULT = "top"
class StandardError
  DEFAULT = "base"
  def shown(x = DEFAULT, k: 2) = "m:#{x}#{k}"
  alias message shown
end
class E < ArgumentError
  DEFAULT = "child"
  alias_method :saved, :message
  def message(x = "own") = "o:" + saved(x, k: 3)
end
class F < E
  alias_method :old, :message
  def message = "f:" + old
end
e = E.new("a")
p e.saved, e.saved("z"), e.message, F.new("q").message
p E.instance_method(:saved).arity
class RuntimeError
  alias_method :kept, :message
  def message(x = "own") = "r:" + kept(x)
end
p RuntimeError.new("a").kept, RuntimeError.new("a").message
