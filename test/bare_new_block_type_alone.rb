# The only block an initialize ever gets is the one a class method's bare `new`
# passes: a class with no other call site, whose yielded value goes in an array.
class Sym
  attr_reader :v
  def initialize(a)
    @v = [a, yield(a)]
  end
  def self.make(a) = new(a) { :x }
end
p Sym.make(1).v

class Str
  attr_reader :v
  def initialize(a)
    @v = [a, yield(a)]
  end
  def self.make(a) = new(a) { "s" }
end
p Str.make(1).v

class Flt
  attr_reader :v
  def initialize(a)
    @v = [a, yield(a)]
  end
  def self.make(a) = new(a) { |q| q + 0.5 }
end
p Flt.make(1).v
