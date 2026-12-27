# An Object method that yields, and a private one, called on the builtin values that had neither.
class Object
  def twice = [yield(1), yield(2)]
  private def hidden(a) = a
end

n = 0
p proc { 1 }.twice { |x| n += x }
p ->(x) { x }.twice { |x| n += x }
p RuntimeError.new("e").twice { |x| n += x }
p 3r.twice { |x| n += x }
p 2i.twice { |x| n += x }
p [1].each.twice { |x| n += x }
p 5.method(:+).twice { |x| n += x }
p Mutex.new.twice { |x| n += x }
p Queue.new.twice { |x| n += x }
p n

def refused
  yield
rescue NoMethodError => e
  puts e.class
end
refused { p 3r.hidden(1) }
refused { p 2i.hidden(1) }
refused { p [1].each.hidden(1) }
refused { p 5.method(:+).hidden(1) }
refused { p Mutex.new.hidden(1) }
begin
  3r.hidden(1)
rescue NoMethodError => e
  puts e.message
end
