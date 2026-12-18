class Operator < Array
  def to_str
    puts "convert"
    "+"
  end
end

operator = Operator.new
p [1, 2, 3].reduce(operator)
p [1, 2, 3].inject(10, operator)
p [1, 2].reduce(Operator.new)
p [].reduce(operator)

class Bag
  include Enumerable
end
class Child < Bag
  def each
    yield 1
  end
end

child = Child.new
p child.reduce(operator)
p child.inject(10, operator)

r = [Bag.new, [1, 2]][ARGV.size]
begin
  r.reduce(3)
rescue TypeError => e
  p e.class
end
begin
  r.inject(:+)
rescue NoMethodError => e
  p e.name
end
