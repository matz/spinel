# The reader can short circuit. A missing writer raises after the RHS
# runs, leaving the backing field unchanged.
class ReadOnly
  attr_reader :x
  def initialize(v) = @x = v
end

a = ReadOnly.new(nil)
b = ReadOnly.new(3)
p(b.x ||= 2)
p(a.x &&= 4)
begin
  a.x ||= (puts "or"; 9)
rescue NoMethodError => e
  p e.name
end
begin
  b.x &&= (puts "and"; 6)
rescue NoMethodError => e
  p e.name
end
p a.x, b.x

class SimpleReader
  def initialize(n) = @v = n
  def x = @v
end
a = SimpleReader.new(3)
p(a.x ||= 2)
begin
  p(a.x &&= 9)
rescue NoMethodError => e
  p e.name
end
p a.x
