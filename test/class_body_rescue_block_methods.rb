# A class body with a rescue or an ensure of its own defines what it defines without one
class LoopBlock
  @b = proc { 7 }
  [:x, :y].each { |n| define_method(n, &@b) }
rescue ArgumentError => e
  puts e.message
end
p LoopBlock.new.x, LoopBlock.new.y

class NamedBlock
  @b = proc { |a = 1| a + 1 }
  define_method(:x, &@b)
ensure
  puts "done"
end
p NamedBlock.new.x, NamedBlock.new.x(5)

class Both
  @b = proc { self.class }
  [:x, :y].each { |n| define_method(n, &@b) }
  define_method(:z, &@b)
  raise "stop"
rescue => e
  puts e.message
else
  puts "else"
ensure
  puts "end"
end
p Both.new.x, Both.new.y, Both.new.z

module Words
  @b = proc { :word }
  define_method(:w, &@b)
rescue ArgumentError
  puts "no"
end
class UsesWords
  include Words
end
p UsesWords.new.w

# a frozen class opened only to read its instance variables refuses nothing
class ReadOnly
  @x = 5
end
ReadOnly.freeze
class ReadOnly
  p @x, defined?(@x), defined?(@y)
rescue FrozenError
  puts "not reached"
end
class ReadOnly
  @x = 6
rescue FrozenError => e
  puts "frozen: #{e.class}"
end

# such a body of a frozen class still refuses a def
class Sealed; end
Sealed.freeze
class Sealed
  def late = 1
  puts "not reached"
rescue FrozenError => e
  puts "frozen: #{e.class}"
else
  puts "else"
ensure
  puts "ensured"
end

# include Math, extend Enumerable
class Calc
  include Math
  def root(x) = sqrt(x)
rescue => e
  p e
end
class Each
  extend Enumerable
  def self.each
    yield 4
    yield 9
  end
rescue => e
  p e
end
p Calc.new.root(16), Each.map { |x| x + 1 }
