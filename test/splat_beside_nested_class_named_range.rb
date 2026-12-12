# A class of the program's own named Range (Herb's, under a module) defines
# to_a: a splat of a value whose class the run time knows converts as Ruby's
# Range does, which the program does not redefine
module Herb
  class Range
    def initialize(from, to)
      @from = from
      @to = to
    end

    def to_a = [@from, @to]
  end
end

def pick(*keys) = keys.size

vals = [[:a, :b], nil, Herb::Range.new(1, 2)]
vals.each { |v| p pick(*v) }
p Herb::Range.new(3, 4).to_a
p (1..3).to_a
