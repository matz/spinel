# t.min_by(*a) where min_by is an attr_reader of the program's: no count is made up for it
class Scores
  include Enumerable
  attr_reader :min_by
  attr_accessor :max_by
  def initialize
    @min_by = :least
    @max_by = :most
  end
  def each
    yield 3
    yield 1
  end
end
def least(t, *a) = t.min_by(*a)
def most(t, *a) = t.max_by(*a)
p least(Scores.new), most(Scores.new)
