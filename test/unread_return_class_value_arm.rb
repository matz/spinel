# A class method that nothing reads compiles as a void C function
# (an_unread_returns). Counter.bump's value is thrown away, so it is void;
# `one` answers a value that may be the class itself (Once#reset answers
# self), so the call `one.bump` inside it dispatches to Counter.bump too,
# through an arm of a `?:` that boxes its answer: that arm answers nil
# after the void call instead of using its value.
module Once
  def one
    @one ||= new
  end

  def reset
    @one = nil
    self
  end
end

class Counter
  extend Once

  def initialize
    @hits = []
  end
  attr_reader :hits

  def self.bump
    one.bump
  end

  def bump
    @hits << 1 if @hits.size < 9
  end
end

class Box
  extend Once
end

Counter.bump
Counter.bump
p Counter.one.hits.size
p Box.one.class
p Box.reset == Box
