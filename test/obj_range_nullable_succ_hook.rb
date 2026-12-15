# Walking an object Range emits a succ bridge for every eligible class.
# Counter's optional Integer must be boxed with its nil flag intact.
class Cursor
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(other) = @n <=> other.n
  def succ = Cursor.new(@n + 1)
end

class Counter
  def initialize(n) = @n = n
  def succ = @n > 0 ? @n + 1 : nil
end

p Counter.new(1).succ, Counter.new(0).succ
p (Cursor.new(2)..Cursor.new(3)).map { |x| x.n }
