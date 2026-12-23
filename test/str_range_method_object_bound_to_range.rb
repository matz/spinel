# A Method of a String Range is bound to the Range itself, not to the Array of
# its members: #size answers nil and #receiver answers the Range.
r = ("a".."c")
p r.method(:size).call
p r.public_method(:size).call
m = r.method(:size)
p m.call
p m.receiver
p r.method(:to_a).receiver
p r.method(:to_a).call
p r.method(:entries).call
p r.method(:include?).call("b")
p r.method(:cover?).call("bb")
p r.method(:first).call
p r.method(:first).call(2)
p r.method(:last).call
p r.method(:last).call(2)
p r.method(:begin).call
p r.method(:end).call
p r.method(:min).call
p r.method(:max).call
p r.method(:count).call
p r.method(:sum).call("")
p r.method(:sort).call
p r.method(:minmax).call
p r.method(:to_s).call
p r.method(:inspect).call
p r.method(:hash).call == r.hash
p r.method(:step).call(2).to_a
p r.method(:to_a).owner
p r.method(:size).owner
p r.method(:to_a).name
p r.method(:size).arity
p r.method(:map).call { _1.upcase }
p r.method(:select).call { _1 > "a" }
r.method(:each).call { print _1 }
puts
p ["b", "z"].map(&r.method(:include?))
p r.send(:size)
p r.size
def size_of(x) = x.method(:size).call
p size_of(("x".."z"))
p ("a"...).method(:size).call rescue p $!.class
# take_while, drop_while and cycle, on a String and an Integer Range
p r.method(:take_while).call { _1 < "c" }
p r.method(:drop_while).call { _1 < "b" }
r.method(:cycle).call(1) { print _1 }
puts
p (1..3).method(:take_while).call { _1 < 3 }
p (1..3).method(:drop_while).call { _1 < 2 }
(1..3).method(:cycle).call(1) { print _1 }
puts
p r.method(:take_while).arity, r.method(:cycle).arity
