# A Method of a parameter whose default is nil, given a Time, a Range, a Symbol or nothing.
def t; p yield; rescue NameError, ArgumentError => e; puts "#{e.class}: #{e.message}"; end
def eq(t = nil) = t.method(:class).call
t { eq(Time.at(0)) }
t { eq }
t { eq(3) }
t { eq("s") }
def ni(t = nil) = t.method(:nil?).call
t { ni(Time.at(0)) }
t { ni }
def ins(t = nil) = t.method(:instance_of?).call(Time)
t { ins(Time.at(0)) }
t { ins }
def isa(t = nil) = t.method(:is_a?).call(Time)
t { isa(Time.at(0)) }
def h(t = nil) = t.method(:hash).call.class
t { h(Time.at(0)) }
def e2(t = nil) = t.method(:==).call(Time.at(0))
t { e2(Time.at(0)) }
t { e2 }
def y(t = nil) = t.method(:year).call
t { y(Time.at(15_000_000)) }
t { y }
def d(t = nil) = t.method(:dup).call
t { d(Time.at(0)) == Time.at(0) }
def rs(t = nil) = t.method(:respond_to?).call(:year)
t { rs(Time.at(0)) }
t { rs }
def q(t = nil) = t.method(:class).call
t { q(1..2) }
t { q(/a/) }
t { q }
def q2(t) = t.method(:class).call
t { q2(1..2) }
t { q2(Object.new) }
t { q2(proc {}) }
t { q2(:a) }
t { q2(Time) }
t { q2(Comparable) }
t { q2(RuntimeError.new("a")) }
t { q2(1r) }
t { q2(1i) }
t { q2("abc".match(/b/)) }
t { q2([1].each) }
t { q2(2**70) }
def sy(t = nil) = t.method(:to_s).call
t { sy(:a) }
t { sy }
