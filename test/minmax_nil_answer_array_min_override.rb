# A minmax block that answers nil raises the comparison's ArgumentError on an
# each of two values, whatever the program makes of Array#min.
class Array
  def min
    :mine
  end
end

class Pairs < Hash
  def each
    yield :b, 2
    yield :a, 1
  end
end

p((Pairs.new.minmax { nil } rescue [$!.class, $!.message]))
p Pairs.new.minmax { |x, y| x[1] <=> y[1] }
p [2, 1].min
