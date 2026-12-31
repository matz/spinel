require_relative "objarity"
class Example
  def fixed(a, b) = a
  def optional(a, b = 0) = a
  def rest(*args) = args
  private def hidden(a) = a
end
class Child < Example
end
obj = Child.new
p ObjectArity.arity(obj, :fixed)
p ObjectArity.arity(obj, :optional)
p ObjectArity.arity(obj, :rest)
p ObjectArity.arity(obj, :hidden)
p ObjectArity.arity([], :push)
p ObjectArity.arity(5, :+)
p ObjectArity.arity(obj, :missing)
p ObjectArity.arity_of(obj, :fixed)
p ObjectArity.arity_named(obj, :optional)
p ObjectArity.arity_held(obj, :rest)
