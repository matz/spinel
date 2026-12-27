# a reopened Random or Enumerator method runs only where the call may reach it:
# once it is defined, and as its visibility allows
def t
  p yield
rescue NoMethodError => e
  puts e.message
end

t { Random.new(4).seed }
t { Random.new(4).method(:seed).call }
x = [Random.new(4), 1].first
t { x.seed }

class Random
  def seed = :late
  private def bytes(*a) = :mine
  private def rand(*a) = :mine
end
class Enumerator
  private def with_index(a = 0) = :wi
  private def each_with_index = :ewi
end

r = Random.new(4)
t { r.seed }
t { x.seed }
t { r.bytes(3).size }
t { x.bytes(3).size }
t { x.rand.class }
e = [7].each
t { e.with_index.class }
t { e.each_with_index.class }
t { e.with_index { |v| p v } }
p Random.new(4).method(:seed).call
