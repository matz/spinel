# ...by Enumerable's to_a, which runs each, by a method_missing, and by a to_a that returns nil
class Once
  include Enumerable
  def initialize(*a) = @a = a
  def each
    puts "each"
    yield @a.shift until @a.empty?
  end
end
class Own
  def slice(*a) = [:slice, a]
end
def sl(e, a) = e.slice(*a)
def fi(e, a) = e.first(*a)
x = ->(*a) { ARGV.empty? ? Once.new(*a) : 2 }
p sl(Own.new, x.(1)), sl([1, 2, 3], x.(1)), fi([1, 2], x.(1)), fi([1, 2], x.())
class Miss
  def respond_to_missing?(n, p = false) = n == :to_a
  def method_missing(n, *a)
    return super unless n == :to_a
    puts "missing to_a"
    [1]
  end
end
class Nil
  def to_a
    puts "nil"
    nil
  end
end
def mi(e, a) = e.first(*a)
p mi([1, 2], ARGV.empty? ? Miss.new : 1)
begin
  p mi([1, 2], ARGV.empty? ? Nil.new : 1)
rescue TypeError => e
  puts e.message
end
