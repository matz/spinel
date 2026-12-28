# Method#owner of a Method taken from a value that may be an object of the
# program's or a builtin's: the class or module whose method it is.
module Sized
  def size = :mixed
end
class Own
  def size = :own
end
class Sub < Own
end
class Mixed
  include Sized
end
class Reader
  attr_reader :size
end
class ReaderSub < Reader
end
Pair = Struct.new(:size)
class Plain
end

def size_of(v) = v.method(:size)
[Own.new, Sub.new, Mixed.new, Reader.new, ReaderSub.new, Pair.new(1), "abc", [1], { a: 1 }].each do |v|
  m = size_of(v)
  p [m.owner, m.unbind.owner, m.name]
end

class Shown
  def inspect = "shown"
end
def inspect_of(v) = v.method(:inspect)
p inspect_of(Shown.new).owner
p inspect_of(Plain.new).owner
p inspect_of("s").owner
p inspect_of(nil).owner
