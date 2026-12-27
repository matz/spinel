# to_s of a variable that is nil where it could hold a Struct or a Data is "", as nil's is; inspect is "nil"
P = Struct.new(:a)
class Q < Struct.new(:b); end
class R < Struct.new(:c)
  def to_s = "R!"
end
class I < Struct.new(:e)
  def inspect = "I?"
end
T = Struct.new(:to_s)
D = Data.define(:d)
class Holder
  attr_accessor :v
  def text = @v.to_s
end
def pick(k, v) = k ? v : nil
no = ARGV.size > 5
x = no ? P.new(1) : nil
y = no ? Q.new(1) : nil
z = no ? R.new(1) : nil
i = no ? I.new(1) : nil
t = no ? T.new("m") : nil
w = no ? D.new(d: 1) : nil
p x.to_s, "#{x}", x.inspect, String(x), [x].join("-"), "a" + x.to_s
p y.to_s, "#{y}", y.inspect
p z.to_s, "#{z}", z.inspect
p i.to_s, "#{i}", i.inspect
p t.to_s, "#{t}", t.inspect
p w.to_s, "#{w}", w.inspect
puts x, y, z, w
print x, y, "|\n"
p x&.to_s, pick(no, P.new(1)).to_s, x.to_s.empty?
p x.to_s.frozen?, i.to_s.frozen?
begin
  x.to_s << "own"
rescue FrozenError => e
  p e.message
end
h = Holder.new
h.v = P.new(9) if no
p h.text
h.v = P.new(7)
p h.text
x = P.new(2); y = Q.new(3); z = R.new(4); i = I.new(6); t = T.new("m"); w = D.new(d: 5)
p x.to_s, "#{x}", y.to_s, z.to_s, "#{z}", i.to_s, i.inspect, t.to_s, w.to_s
