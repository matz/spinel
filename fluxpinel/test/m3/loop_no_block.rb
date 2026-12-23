# loop with no block is an Enumerator, and loop is reached by self and by a send
def t; p yield; rescue Exception => e; p e.class, e.message; end
pr = nil
t { loop.class }
t { loop(&pr).class }
t { self.loop(&pr).class }
t { Kernel.loop(&pr).class }
t { send(:loop, &pr).class }
t { loop(&pr).size }
t { loop.with_index { |x, i| break i } }
def fwd(&b) = loop(&b)
t { fwd.class }
t { fwd { break 3 } }
t { e = loop(&pr); n = 0; e.next rescue p $!.class; n }
p self.loop { break 1 }
p send(:loop) { break 2 }
o = Object.new; p o.send(:loop) { break 3 }
def u; p yield; rescue NoMethodError; puts "NoMethodError"; end
u { o.loop { break 4 } }
u { o.loop.class }
class Q; def loop = "own"; def go = loop(&nil); end
p Q.new.go
p self.loop.size, loop.inspect, Kernel.loop.inspect
p loop.next rescue p $!.class

# an undefined loop is missed, or goes to method_missing
def m; p yield; rescue NoMethodError => e; p e.name; end
class Un; undef_method :loop; def go = loop(&nil); def gb = loop { 5 }; def pa(&b) = loop(&b); end
m { Un.new.go }
m { Un.new.gb }
m { Un.new.pa { break 6 } }
s = Object.new
class << s; undef_method :loop; def go = loop(&nil); end
m { s.go }
class UC; class << self; undef_method :loop; def go = loop(&nil) end end
m { UC.go }
class Mm; undef_method :loop; def method_missing(n, *a, &b) = [n, a, !b.nil?]; def go = loop(&nil); def gb = loop { 7 }; end
p Mm.new.go, Mm.new.gb
class Priv; private def loop = :priv; def go = loop(&nil) end
p Priv.new.go
