# A write through a nil instance variable is rescued where the C compiler
# moves the faulting path away from the rest of the method.
class Point
  attr_accessor :x
  def initialize = (@x = 0)
end

class Holder
  def fill = (@pt = Point.new; self)
  def write = (@pt.x = 1)
  def read = @pt.x
end

[Holder.new, Holder.new.fill].each do |h|
  begin
    h.write
    puts "wrote #{h.read}"
  rescue NoMethodError
    puts "rescued"
  end
end

begin
  Holder.new.write
rescue NoMethodError
  puts "rescued"
end
p Holder.new.fill.write
