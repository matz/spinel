# A private method called with a block argument on a boxed receiver raises
# NoMethodError with the receiver, after the argument runs; a public method
# of another class of the value takes the block.
class P
  private

  def pb(x, &b) = b.call(x)
  def py(x) = yield(x)
end

class Q
  def pb(x, &b) = b.call(x + 1)
  def py(x) = yield(x + 2)
end

def side(v)
  puts "side #{v}"
  v
end

q = [P.new, Q.new][0]
begin
  q.pb(side(1), &proc { |v| v * 10 })
rescue NoMethodError => e
  p [e.name, e.receiver.equal?(q)]
end
begin
  q.py(side(2)) { |v| v * 100 }
rescue NoMethodError => e
  p [e.name, e.receiver.equal?(q)]
end
r = [Q.new, P.new][0]
begin
  p r.pb(side(3), &proc { |v| v * 10 })
rescue NoMethodError => e
  p [e.name, e.receiver.equal?(r)]
end

# a private method called in the argument raises with its own receiver
class S
  private def secret = 5
end
s = S.new
begin
  q.pb(s.secret, &proc { |v| v })
rescue NoMethodError => e
  p [e.name, e.receiver.equal?(s)]
end
