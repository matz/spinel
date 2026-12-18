# A method a conditional reopen of Integer or String defines answers through
# the reopen's entry: a blockless Integer#times / #upto, and a String#partition
# on a value read out of an Array, whichever version runs.

def show
  p 3.times.class
  p 3.upto(5).class
  p [+"abc", 1][0].partition("b")
  p ["abc", 2][0].partition("b")
  p [1, 2].partition(&:odd?)
end

show
p 3.times.to_a
p 2.upto(4).map { |i| i * 10 }

if ARGV.size < 5
  class Integer
    def times = 9
    def upto(x) = 7
  end
  class String
    def partition(x) = "mine"
  end
end

show
p 3.times
p 3.upto(5)
