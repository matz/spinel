# ...from an attribute, a Hash, an Array element, a global, and a local a
# conditional write leaves nil.
def t; yield; rescue NameError, TypeError, NotImplementedError => e; puts "#{e.class}: #{e.message}"; end
class K
  attr_accessor :n
  def pick(a, x) = a.find_index(x)
end
k = K.new
t { p k.n.method(:nil?).call }
k.n = 4
t { p k.n.method(:succ).call }
t { p K.new.pick([1, 2], 5).method(:inspect).call, K.new.pick([1, 2], 2).method(:inspect).call }
h = { a: 1 }
t { p h[:b].method(:nil?).call, h[:a].method(:+).call(2) }
t { p [1, 2][7].method(:class).call, [1, 2][1].method(:class).call }
$g = "abc".index("z")
t { p $g.method(:to_a).call }
x = 5
x = nil if "q".size == 1
t { p x.method(:to_s).call.empty? }
t { p x.method(:instance_of?).call(NilClass) }
ms = ["a/b", "b"].map { |s| s.index("/").method(:to_s) }
p ms.map(&:call), ms.map(&:owner), ms.map(&:arity)
p ["a/b", "b"].map { |s| s.index("/").method(:nil?).to_proc.call }
c = "a/b".index("/").method(:+)
p [1, 2].map(&c), c.unbind.bind(9).call(1)
case 1 when "ab/".index("b").method(:==) then puts "hit" else puts "miss" end
t { "ab".index("z").method(:abs) }
p "ab".index("z").public_method(:nil?).call
p 3.method(:+).call(4), 7.pred.method(:-).call(1)
f = "ab".index("z")
p f.method(:respond_to?).call(:to_a), f.method(:object_id).call == nil.object_id
