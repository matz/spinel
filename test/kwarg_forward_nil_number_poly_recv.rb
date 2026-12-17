# A keyword whose value is an Integer or a Float that can be nil, forwarded
# to a receiver of more than one class: the dispatch holds it boxed with its
# nil, as a positional, and each arm converts it, here forwarding a nil
# default (`max_age: max_age`) that the plain temp unwrapped with a TypeError.
class Res
  def initialize = @lines = []
  def set(name, max_age: nil, ratio: nil)
    line = +name
    line << " max_age=#{max_age}" if max_age
    line << " ratio=#{ratio}" if ratio
    @lines << line
    nil
  end
  def lines = @lines
end

class Other
  def set(name, max_age: nil, ratio: nil) = nil
end

class Facade
  def self.set(name, max_age: nil, ratio: nil)
    puts "class arm #{name} #{max_age.inspect} #{ratio.inspect}"
  end
end

class Dsl
  def initialize(res) = @res = res
  def set(name, max_age: nil, ratio: nil) = @res.set(name, max_age: max_age, ratio: ratio)
end

res = Res.new
Dsl.new(Other.new).set("other")
d = Dsl.new(res)
d.set("both", max_age: 60, ratio: 0.5)
d.set("neither")
d.set("int only", max_age: 0)
d.set("float only", ratio: 1.25)
d.set("explicit nil", max_age: nil)
puts res.lines

Dsl.new(Facade).set("facade")
Dsl.new(Facade).set("facade", max_age: 7)
