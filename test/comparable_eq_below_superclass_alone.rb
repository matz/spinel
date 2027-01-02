# spinel: share
# The one == of the program is a superclass's `self == x`, and the <=> that
# Comparable's asks below it is reached by nothing else: it is kept, the rescue
# and the ensure around the call are for its raise, and what is read before and
# after the call sees its writes.
class Base
  def initialize(n)
    @n = n
    @asked = 0
  end

  def ==(o) = true

  def try(x)
    self == x ? "equal" : "not equal"
  rescue ArgumentError => e
    e.message
  end

  def ensured(x)
    self == x
  ensure
    @asked += 100
  end

  def asked = @asked
  def around(x) = [@asked, self == x, @asked]
  def sum(x) = @asked + (self == x ? 10 : 20) + @asked
end

class Sub < Base
  include Comparable
  def <=>(o)
    @asked += 1
    raise ArgumentError, "no order with #{o}" if o < 0
    @n - o
  end
end

[Base.new(1), Sub.new(1)].each do |a|
  p a.try(1), a.try(2), a.try(-1)
  p a.around(1), a.sum(2)
  begin
    a.ensured(-1)
  rescue ArgumentError
    puts "raised"
  end
  p a.asked
end
