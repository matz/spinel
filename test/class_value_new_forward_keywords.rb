# An unrelated initializer cannot determine what a builtin accepts.
class Empty
  def initialize
  end
end

def make(k, ...)
  k.new(...)
end

def keywords
  p :keywords
  {capacity: 8}
end

def block
  p :block
  proc { 0 }
end

[String].each do |k|
  p make(k, "x", **keywords, &block)
  p make(k, "y", **{})
  args = ["a"]
  h = {capacity: 1}
  p k.new(*args, **h, &(args[0] = "changed"; proc { 0 }))
  p args
end

[Array].each { |k| p make(k, 3, **{}) { |i| i } }
[Hash].each do |k|
  p make(k, 5, capacity: 3).default
end
