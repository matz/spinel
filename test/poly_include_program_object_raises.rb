# include? and member? on a boxed value that is an object of a program class
# with no such method raise NoMethodError. A program Enumerable, a subclass
# of Array and a String in the same slot return true or false.
class P
  def one(a) = a
end
class E
  include Enumerable
  def each
    yield "a"
    yield "b"
  end
end
class L < Array
end
def inc(o) = o.include?("b")
def mem(o) = o.member?("b")
def snd1(o, m, a) = o.__send__(m, a)
vals = [P.new, "abc", E.new, L.new(["b"]), ["x"], { "b" => 1 }]
vals.each do |o|
  r = begin
    inc(o)
  rescue NoMethodError => e
    e.message
  end
  p r
end
[P.new, E.new].each do |o|
  p((mem(o) rescue $!.class))
  p((snd1(o, "include?".to_sym, "b") rescue $!.class))
end
