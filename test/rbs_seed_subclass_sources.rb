class Sub < Hash
  def tag = :sub
end
class SA < Array
  def tag = :sa
end
class SS < String
  def tag = :ss
end

#: (Hash[Symbol, Integer]) -> String
def take(h) = "#{h.class} #{h.respond_to?(:tag)} #{h[:a].inspect}"
#: (Array[Integer]) -> String
def ta(a) = "#{a.class} #{a.respond_to?(:tag)} #{a.size}"
#: (String) -> String
def ts(s) = "#{s.class} #{s.respond_to?(:tag)} #{s.size}"

# a constant alias of the class
S2 = Sub
A2 = SA
T2 = SS
puts take(S2[a: 1])
puts ta(A2[1])
puts ts(T2.new("q"))

# a class made by Class.new, named by a constant
K = Class.new(Sub)
puts take(K[a: 2])

# a Struct member and a Data member
St = Struct.new(:h)
puts take(St.new(Sub[a: 15]).h)
Dt = Data.define(:h)
puts take(Dt.new(h: Sub[a: 16]).h)
st = Struct.new(:a, :s).new(SA[1, 2], SS.new("xy"))
puts ta(st.a), ts(st.s)

# a method made by define_method
class Maker
  define_method(:mk) { Sub[a: 10] }
  define_method(:arr) { SA[3] }
  define_method(:str) { SS.new("abc") }
end
puts take(Maker.new.mk)
puts ta(Maker.new.arr), ts(Maker.new.str)

# a renamed method, and a method found by method_missing
class Maker
  def plain = Sub[a: 11]
  alias_method :renamed, :plain
  alias other plain
end
puts take(Maker.new.renamed)
puts take(Maker.new.other)

class Ghost
  def method_missing(name, *) = Sub[a: 12]
  def respond_to_missing?(*) = true
end
puts take(Ghost.new.anything)

# a value a builtin hands back from its block
v = catch(:done) { throw :done, Sub[a: 8] }
puts take(v)
puts take(1.then { Sub[a: 30] })
puts take(1.yield_self { Sub[a: 31] })
puts ta([1].each_slice(1).map { SA[4] }.first)

# a break value, and the object each_with_object and inject answer
puts take(loop { break Sub[a: 1] })
puts take([1].each_with_object(Sub[a: 20]) { })
puts take([1].inject(Sub[a: 21]) { |acc, _| acc })
