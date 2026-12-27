# A public top-level def, or a private one a send or a Method reaches, on any
# receiver: an object, a String, an Array, a class, and an Integer, which is
# frozen.
public def seen = @seen
public def mark(v)
  @seen = v
  self
end
def bump = @k = (@k || 0) + 1
s = +"s"
p s.mark(1).seen, @seen
a = [1]
a.mark(2)
p a.seen, String.new.seen, 5.seen, :a.seen, nil.seen, @seen
begin
  5.mark(1)
rescue => e
  p e.class, e.message
end
p mark(3).equal?(self), seen, @seen
class K; attr_reader :k; end
k = K.new
k.send(:bump)
p k.send(:bump), k.k, @k, k.method(:bump).call, k.k
o = Object.new
o.send(:bump)
o.mark(7)
p o.instance_variables, o.instance_variable_get(:@k), o.instance_eval { [@k, @seen] }, @k
