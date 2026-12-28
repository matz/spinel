# spinel: share
# === on a class that includes Comparable ahead of a superclass's yielding ==:
# Comparable#== runs Own#<=> directly without calling Base#==.
class Base
  attr_reader :n
  def initialize(n) = @n = n
  def ==(x)
    yield x if block_given?
    true
  end
end

class Own < Base
  include Comparable
  #: (Own) -> Integer
  def <=>(x) = n - x.n
end

p Own.new(1) === Own.new(2)
p Own.new(1) === Own.new(1)
