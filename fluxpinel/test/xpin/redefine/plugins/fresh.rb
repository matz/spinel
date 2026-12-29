class Acc
  def thrice = n * 3
end
class More < Struct.new(:n)
  def twice = n * 20
end
p Acc.new(1).thrice, More.new(1).twice
