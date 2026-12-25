# A builtin value compared with a rescued exception by ==, != or ===, or as a
# `when` over one: a number asks the exception's own ==, and nothing else is
# equal to it.
class Eq < StandardError
  def ==(o) = o == 1 || o == "a" || o == 1.5 || o == 2r || o == 1i
end
class ScriptError
  def ==(o) = o == 3
end
def get(k, m = "a")
  raise k, m
rescue Exception => x
  x
end
def maybe(f) = (get(IOError) if f)
y, z, w = get(Eq), get(IOError), get(NotImplementedError)
p 1 == y, 3 == y, 1 != y, 1 === y, 1.5 == y, 2r == y, 2r === y, 2r != y, 1i == y, 1i === y, 2**70 == y
p 1 == z, 1 != z, 1.5 === z, 2r == z, 1i != z, 3 == w, 1 == w
p "a" == y, "a" != y, "a" === y, :a == y, true == y, nil == y, [1] == y, { a: 1 } == y, [] != y
none = maybe(ARGV.size > 3)
s = ARGV.size > 3 ? "a" : nil
p s == none, s == z, nil == none, s != none
p [1, 3, "a", 1.5, :a, nil].map { |e| [e == y, e != y, e === y] }
def kind(e)
  case e
  when "a", :a, true then :other
  when 7, 1.5 then :float
  when 3 then :int
  when 1i then :complex
  else :none
  end
end
p kind(y), kind(z), kind(w)
r = case y when 2r then :rational else :none end
p r
case z
when 1, 2.5 then p :hit
else p :miss
end
def arg(o) = (puts "arg"; o)
p (puts "recv"; 1) == arg(y)
