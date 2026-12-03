# spinel: defer-refusals
# Base#reload's `initialize(x, nil)` runs on a Base alone: Sub's reload is
# its own. An alias_method of a computed name (aasm's
# `klass.__send__(:alias_method, "#{name}_#{namespace}", name)`) can make
# an alias of reload only in a class its receiver can be, and no Base or Sub
# Class value is handed on to one: the nil is not checked against Sub's
# Integer parameter. The alias itself is unsupported (deferred, not run).
class Base
  def initialize(a, b = nil)
    @v = "#{a}/#{b.inspect}"
  end

  attr_reader :v

  def reload(x) = initialize(x, nil)
end

class Sub < Base
  def initialize(a = 0, b = 1)
    @v = "sub #{a + b}"
  end

  def reload(x) = initialize(x, 2)
end

class Model
  def go = :go
end

def alias_event(klass, name)
  klass.__send__(:alias_method, "#{name}_x", name)
end

alias_event(Model, ARGV[0] || "go") if ARGV.size > 3
b = Base.new(1)
s = Sub.new(1, 2)
b.reload(5)
s.reload(5)
p b.v, s.v
