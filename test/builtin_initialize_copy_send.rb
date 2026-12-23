# initialize_copy of Array, Hash and String, reached by send, __send__ and bind_call, replaces the contents
a = [3]
a.send(:initialize_copy, [1, 2])
p a
a.__send__(:initialize_copy, [9])
p a
Array.instance_method(:initialize_copy).bind_call(a, [4, 5])
p a

h = {z: 1}
h.send(:initialize_copy, {a: 2})
p h
Hash.instance_method(:initialize_copy).bind_call(h, {b: 3})
p h

s = +"xy"
s.send(:initialize_copy, "abc")
p s
String.instance_method(:initialize_copy).bind_call(s, "q")
p s

# the receiver as the argument leaves the contents
a = [1, 2]
a.send(:initialize_copy, a)
p a
a.replace(a)
p a

# a subclass receiver, with and without an initialize_copy of its own
class SubA < Array; end
class SubH < Hash; end
class SubS < String; end
class OwnA < Array; def initialize_copy(o); super; push(:own); end; end
sa = SubA.new([3]); sa.send(:initialize_copy, [1, 2]); p sa
sh = SubH.new; sh[:z] = 1; sh.send(:initialize_copy, {a: 2}); p sh
ss = SubS.new("xy"); ss.send(:initialize_copy, "abc"); p ss
oa = OwnA.new([3]); oa.send(:initialize_copy, [7]); p oa

# the argument converts as replace's does: an Array subclass instance, to_ary, to_hash, to_str, else TypeError
def t; p yield; rescue TypeError => e; puts "#{e.class}: #{e.message}"; end
class A6 < Array; end
class A8 < Array; end
class WA; def to_ary = [7, 8]; end
class WH; def to_hash = {k: 1}; end
class WS; def to_str = "ws"; end
ta = [3]
th = {z: 1}
ts = +"xy"
t { A6.new([1]).send(:initialize_copy, A8.new([9])) }
t { ta.send(:initialize_copy, 5) }
t { ta.send(:initialize_copy, nil) }
t { ts.send(:initialize_copy, 5) }
t { ts.send(:initialize_copy, :sym) }
t { ta.send(:initialize_copy, WA.new); ta }
t { th.send(:initialize_copy, WH.new); th }
t { ts.send(:initialize_copy, WS.new); ts }
