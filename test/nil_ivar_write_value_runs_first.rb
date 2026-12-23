# The value of a write through nil runs before the NoMethodError, in a
# rescued body too.
class Point
  attr_accessor :x
  def initialize = (@x = 0)
end

class Holder
  def fill = (@pt = Point.new; self)

  def eff(v)
    puts "eff #{v}"
    v
  end

  def plain
    @pt.x = eff(1)
    puts "stored #{@pt.x}"
  rescue NoMethodError
    puts "nomethod"
  end

  def sum
    @pt.x = eff(2) + eff(3)
    puts "stored #{@pt.x}"
  rescue NoMethodError
    puts "nomethod"
  end

  def local
    pt = @pt
    pt.x = eff(4)
    puts "stored #{pt.x}"
  rescue NoMethodError
    puts "nomethod"
  end

  def raising
    @pt.x = Integer("x")
    puts "stored"
  rescue NoMethodError
    puts "nomethod"
  rescue ArgumentError
    puts "argument"
  end
end

[Holder.new, Holder.new.fill].each do |h|
  h.plain
  h.sum
  h.local
  h.raising
end
