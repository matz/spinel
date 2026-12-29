# Struct, and names Object has
S = Struct.new(:a, :b)
s = S.new(1, 2)
def s.to_s = "one"
puts s.to_s, s.inspect
p s.hash == S.new(1, 2).hash
def s.a = 50
puts s.to_s, s.a, s.b
def s.inspect = "mine"
p s
class K; end
k = K.new
def k.frozen? = 7
p k.frozen?, k.itself.equal?(k), k.to_s.start_with?("#<K")
def k.to_s = "kk"
p k.to_s, "#{k}"
def k.==(o) = true
p k == 3, k.eql?(3)
def k.each
  yield 1
  yield 2
end
k.each { |x| p x }
class KB; end
def show(kb) = [kb.frozen?, kb.nil?, kb == 1, kb.to_s.class, kb.hash.class, !kb]
kb = KB.new
p show(kb)
def kb.frozen? = 7
p show(kb)
def kb.nil? = "nil"
def kb.==(o) = o
def kb.to_s = "kk"
p show(kb), show(KB.new), show(kb.dup)
def kb.hash = 12
def kb.! = :not
p show(kb), show(kb.dup)
D = Data.define(:x)
d = D.new(x: 1)
p d, d == D.new(x: 1), d.to_s
begin
  def d.zork = 1
rescue => e
  p e.class
end
