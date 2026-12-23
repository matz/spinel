# `&.` on a value known only at run time, one of them a Hash subclass with its
# own each, asks nothing of a program's NilClass#equal?.
class NilClass
  def equal?(other) = true
end

class Pairs < Hash
  def each
    yield [1, 2]
    self
  end
end

h = Pairs.new
h[:z] = 0
[h, nil, [5]].each do |o|
  p o&.first(1)
  p o&.map { |x| x }
end
