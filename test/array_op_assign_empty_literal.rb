# spinel: gc-stress
ints = [1, 2, 2, 3]
before = ints
ints -= []
p ints
p ints.equal?(before)

floats = [1.5, 2.5]
floats -= []
p floats

words = ["a", "a", "b"]
words -= Array.new
p words
words |= []
p words
words &= []
p words

class Holder
  def initialize
    @items = [2, 3, 3]
  end

  def take
    @items -= []
  end
end
p Holder.new.take

# A Hash operand is still a TypeError when it runs.
list = [1]
begin
  list -= {}
rescue TypeError
  puts "rescued"
end
