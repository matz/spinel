# spinel: share
# An exception held as its own class and the same one bound by a rescue of a
# builtin class are one object to `==`, and two equal ones are equal.

class Err < StandardError
  def same?(o) = self == o
end
class Other < StandardError; end
def eq(a, b) = a == b
def ne(a, b) = a != b

own = Err.new("a")
begin
  raise own
rescue StandardError => e
  p e.same?(e)
  p eq(own, e), eq(e, own), ne(own, e), ne(e, own)
  p [own] == [e], [own].include?(e), [e].index(own), [e, 1].count(own), { k: own } == { k: e }
  boxed = [e, 1][0]
  p own == boxed, boxed == own, own != boxed
  p(case e when own then :own else :other end)
  # the class, the message and the backtrace decide between two
  p eq(Err.new("a"), e), eq(e, Err.new("a")), eq(e, Other.new("a")), eq(e, StandardError.new("a")), eq(e, "a"), eq(nil, e)
end

fresh = [Err.new("m"), Err.new("n"), Other.new("m"), StandardError.new("m")]
def made(k) = k.new("m")
builtin = [Err, Other, StandardError].map { |k| made(k) }
p fresh.map { |a| builtin.map { |b| a == b } }
p builtin.map { |a| fresh.map { |b| a != b } }

# An `==` of the class's own is asked whichever side it is on the left of, held
# as the class or as the rescue binds it, and is never asked of the right side.
class Yes < StandardError
  def ==(o) = true
end
class No < StandardError
  def ==(o) = false
end
class Code < StandardError
  attr_reader :code
  def initialize(code)
    @code = code
    super("code #{code}")
  end
  def ==(o) = o.is_a?(Code) && code == o.code
end
class Loud < StandardError
  def ==(o)
    puts "asked #{message}"
    message == "a"
  end
end
yes = Yes.new("a")
begin
  raise yes
rescue StandardError => e
  p e == yes, yes == e, e != yes, yes != e
  p eq(yes, e), eq(e, yes), ne(yes, e), ne(e, yes)
  p eq(e, Yes.new("b")), eq(Yes.new("b"), e), eq(e, 1), eq(StandardError.new("a"), e), eq(Err.new("a"), e)
end
no = No.new("a")
begin
  raise no
rescue StandardError => e
  p e == no, no == e, e != no, no != e
  p eq(no, e), eq(e, no), ne(no, e), ne(e, no)
  p eq(e, No.new("a")), eq(No.new("a"), e), eq(e, nil)
end
code = Code.new(1)
begin
  raise code
rescue StandardError => e
  p e == code, code == e, e != code, code != e
  p eq(code, e), eq(e, code), eq(e, Code.new(1)), eq(Code.new(1), e), eq(e, Code.new(2)), eq(Code.new(2), e), eq(e, Err.new("code 1"))
  p [Code.new(1), Code.new(2), 1].index(e), [Code.new(1), Code.new(2)].map { |o| o != e }
end
loud = Loud.new("a")
begin
  raise loud
rescue StandardError => e
  p e == loud, loud == e, eq(e, Loud.new("b")), eq(Loud.new("b"), e), ne(loud, e)
end
