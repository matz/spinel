# A class method named arity elsewhere in the program, which answers nil,
# is no target of `arity` on a value that holds a Proc or a Method: the
# comparison reads the Integer the Proc or the Method answers.
module Digest
  def self.arity(given)
    raise ArgumentError, "too many" if given > 1
  end
end

class Sub
  def initialize(listener)
    @listener = listener
  end

  def notify(x)
    if @listener.arity == 1
      @listener.call(x)
    else
      @listener.call(x, x)
    end
    nil
  end
end

def two(a, b)
  puts "two #{a} #{b}"
end

Sub.new(->(a) { puts "one #{a}" }).notify(1)
Sub.new(method(:two)).notify(2)
p Digest.arity(1)

# ...and where the value may hold the module, its nil is read as nil
module Quiet
  def self.arity = nil
  def self.call(a, b) = puts("quiet #{a} #{b}")
end

class Box
  def initialize(l) = @l = l
  def run(x) = @l.arity == 1 ? @l.call(x) : @l.call(x, x)
  def ar = @l.arity
end
Box.new(->(a) { puts "box #{a}" }).run(3)
Box.new(Quiet).run(4)
p Box.new(Quiet).ar
p Box.new(method(:two)).ar
