# A program with Array methods of its own gets the values its each yields
# from Enumerable, and a failed min_by comparison stops its block.
class Array
  def <<(x) = push(x, x)
  def flatten(*) = [:fl]
end

class Rd
  include Enumerable
  def each
    yield 3
    yield 1
  end
end

p Rd.new.map { |a| a }
p Rd.new.flat_map { |a| a }
p Rd.new.select { |a| a > 0 }
p Rd.new.filter_map { |a| a }
p Rd.new.partition { |a| a > 1 }
p Rd.new.group_by { |a| a }
p Rd.new.take_while { |a| a > 1 }
p Rd.new.find { |a| a == 1 }
p Rd.new.sum { |a| a }
Rd.new.each_slice(2) { |a| p a }
