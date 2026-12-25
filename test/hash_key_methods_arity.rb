# A key whose eql? takes no parameter, or whose hash needs one, raises
# ArgumentError where the key is hashed or compared.
require "set"
class A
  def eql? = true
  def hash = 1
end
class B
  def eql?(o) = true
  def hash(x) = 1
end
class C
  def hash(x) = 1
end
def t
  p yield
rescue ArgumentError => e
  puts e.message
end
a, b = A.new, A.new
t { [a, b].uniq.size }
t { [a, b, 1].uniq { |x| x }.size }
t { {a => 1}[b] }
t { {a => 1}.key?(b) }
t { h = {a => 1}; h[b] = 2; h.size }
t { [a, b].tally.size }
t { [a, b].group_by { |x| x }.size }
t { Set[a, b].size }
t { [[a], [b]].uniq.size }
# the same object is not compared
t { [a, a].uniq.size }
t { {a => 1}[a] }
t { {a => 1}.key?(1) }
t { [B.new, B.new].uniq.size }
t { {B.new => 1}.size }
t { [C.new, C.new].uniq.size }
t { {C.new => 1}.size }
# a hash called with its defaults, one of which uses a local of its own
class D
  def hash(a = (y = 1; y + 1)) = a
  def eql?(o) = true
end
class F
  def hash(k:) = 1
end
class G
  def hash(a = (y = 1; y + 1)) = "s"
end
t { [D.new, D.new].uniq.size }
t { {F.new => 1}.size }
t { G.new.hash }
