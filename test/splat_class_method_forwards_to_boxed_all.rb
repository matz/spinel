# A class method that hands its splat on to the same name of a value of any class, which may be such a class again:
# the split of the call by its receiver and the one by its count each made the other's call anew, without end.
class Base
  def self.all = []
  def self.partition(*args, &blk) = all.partition(*args, &blk)
  def self.each_with_index(*args, &blk) = all.each_with_index(*args, &blk)
end

class Mine < Base
  def self.all = [3, 4]
end

class Nested < Base
  def self.all = [Mine, 1][0]
end

[Mine, Base, Nested, [1, 2]].each do |x|
  p x.partition { |v| v.odd? }
  x.each_with_index { |v, i| p [v, i] }
end

p ["a-b", Mine][0].partition("-")
def forward(x, *a)
  x.partition(*a) { |v| v.odd? }
end
p forward(Mine)
begin
  forward(Mine, 1, 2)
rescue ArgumentError => e
  puts e.message
end
