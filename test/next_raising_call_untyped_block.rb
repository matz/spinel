# `next` with a call that always raises, in a block whose answer has no type of its own.
def t
  r = yield
  r
end
x = [1, 2]
class Pt; def initialize(a) = @a = a; attr_reader :a; end
S = Struct.new(:q)
def go
  yield
rescue NoMethodError => e
  p e.message
end
go { t { next x[0].zork } }
go { p t { next Pt.new(3) }.a }
def t2 = yield.a
go { t2 { next x[0].zork } }
go { p t2 { Pt.new(4) } }
def t3 = yield << "b"
go { t3 { next x[0].zork } }
go { p t3 { +"a" } }
def t4 = yield.first
go { t4 { next x[0].zork } }
go { p t4 { (1..3) } }
def t5 = (v = yield; v ? 1 : 2)
go { t5 { next x[0].zork } }
go { p t5 { true } }
def t6 = (v = yield; v.to_s)
go { t6 { next x[0].zork } }
go { p t6 { 2.5 } }
def t7 = (v = yield; v.to_s)
go { t7 { next x[0].zork } }
go { p t7 { :s } }
def t8 = (v = yield; v.keys)
go { t8 { next x[0].zork } }
go { p t8 { {a: 1} } }

def u = yield + 1
p(u { next x[0].zork(3) if x.size > 1; 5 }) rescue p $!.class
p(u { next x[0].zork(3) if x.size > 5; 5 }) rescue p $!.class
begin; q = x.map { |e| next e.zork(1) }; p q; rescue NoMethodError => e; p e.class; end
begin; q = x.each { |e| next e.zork(1) }; p q; rescue NoMethodError => e; p e.class; end
begin; q = loop { break x[0].zork(1) }; p q; rescue NoMethodError => e; p e.class; end
begin; q = [3].each { |e| break x[0].exception("a") }; p q; rescue NoMethodError => e; p e.class; end
