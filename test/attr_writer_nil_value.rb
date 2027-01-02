# `o.mark = v` read as a value, where v is a nil that runs something and o may be of a class whose writer is an
# attribute or of one that defines it: the attribute is written too.
class Slot
  attr_accessor :mark
  def initialize = @mark = 5
end
class Thin < Slot
end
class Loud
  attr_reader :mark
  def mark=(v)
    puts "loud"
    @mark = v
    :ignored
  end
end
def none
  puts "rhs"
  nil
end
def set(o)
  p(o.mark = none)
  o
end
def last(o) = o.mark = puts("put")
def chain(o)
  z = o.mark = (puts "paren"; nil)
  [z, o&.mark = none]
end
[Slot, Thin, Loud].each do |k|
  p set(k.new).mark
  p last(k.new), chain(k.new)
end
# beside a SizedQueue's own writer
class Limit
  attr_accessor :max
end
class Shout
  def max=(v)
    puts "shout"
  end
end
def cap(o)
  p(o.max = puts("cap"))
rescue TypeError => e
  puts e.class
end
def cap_list(o)
  p(o.max = [])
rescue TypeError => e
  puts e.class
end
[Shout.new, Limit.new, SizedQueue.new(1)].each do |o|
  cap(o)
  cap_list(o)
end
