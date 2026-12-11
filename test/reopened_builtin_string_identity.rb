# a reopened builtin's method answering a String (handle), read in every
# consumer position: identity, mutation through another reference, frozen?
class String
  def me = self
  def twin = self + ""
  def first1 = self[0]
  def tag(x) = x
end
class Array
  def head = self[0]
  def label = "arr"
end
class Hash
  def kname = self[:k]
end
class Object
  def oname = "obj"
end
class Integer
  def word = to_s
end
srcs = [+"abc", +"a", +"", "lit", "", "z"]
srcs.each do |s|
  t = s.me
  a = [s.me, 1]
  h = { k: s.me }
  puts [t.equal?(s), a[0].equal?(s), h[:k].equal?(s), s.me.frozen?, s.twin.equal?(s)].inspect
  unless s.frozen?
    t << "!"
    puts [s, a[0], h[:k]].inspect
  end
  puts "#{s.me}|#{s.first1.inspect}|#{s.tag(s).equal?(s)}"
end
x = [+"q", +"r"]
y = x.head
y << "1"
p x
p [x.head, 2]
p x.label.frozen?
p [x.label, 3]
hh = { k: +"hv" }
kv = hh.kname
kv << "2"
p hh
p [hh.kname, nil].first.equal?(hh[:k])
p 5.oname
p [5.oname, 1.5]
p 42.word
p [42.word, :s]
w = 42.word
w << "x"
p w
def poly_of(f) = f ? "abc".me : 1
p poly_of(true)
p poly_of(false)
