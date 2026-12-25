# A Method captured on a value that may hold a delegator or the object it
# hands calls to: the delegator's capture is its method_missing's, which
# respond_to_missing? allows, and the plain value's is the builtin's.
class W
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
  def respond_to_missing?(m, priv = false) = @o.respond_to?(m, priv)
end

def total(w)
  w.method(:sum).call { |x| x * 2 }
end
p total(W.new([1, 2]))
p total([3])

w = W.new([4, 5, 6])
w = [7] if ARGV.size > 9
m = w.method(:size)
p m
p m.call
p m.owner
begin
  w.method(:upcase)
rescue NameError => e
  p e.class
  puts e.message
end
