# The module a class method makes from its arguments reads a constant and a class
# variable of the class that calls it, its own.
class Example
  LIMIT = 3
  @@n = 2
  def self.make(name)
    include(Module.new { attr_reader name; def k = [LIMIT, @@n] })
  end
  def gone = 1
  undef gone
  make :x
end
p Example.new.k, Example.new.x

class Holder
  __module_macro_1 = :original
  def self.make_second(unused, name) = include(Module.new { attr_reader name })
  class << self
    def make_third(name) = include(Module.new { attr_reader name; def third = 3 })
  end
  make_second :ignored, :second
  make_third :last
  p __module_macro_1
end
p Holder.new.second, Holder.new.last, Holder.new.third
