# A call on a receiver the program boxes, to a method whose parameter holds
# a Bignum somewhere in the run, given an Integer that fits a machine word:
# the Integer is widened for the method, as a direct call widens it
class Acc
  if ARGV.empty? then attr_accessor :n else 7 end
end
a = Acc.new
a = [1, a].last
a.n = 3
p a.n
a.n = 2**65 + 1
p a.n

class Box
  if ARGV.empty?
    def put(v)
      @v = v
    end
  end
  def get = @v
end
b = [nil, Box.new].last
b.put(4)
p b.get
b.put(-(2**70))
p b.get

class Sum
  def add(x, y) = x + y
end
s = [0, Sum.new][1]
p s.add(1, 2)
p s.add(2**64, 5)
