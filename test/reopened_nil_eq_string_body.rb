# A NilClass `==` whose body compares Strings: the comparison in the body,
# on a String that is never nil, is the String's own and answers true or
# false, whatever type the program's `==` gives such a call.
class NilClass
  def ==(o) = o.to_s == "none"
  def eql?(o) = o.to_s.eql?("none")
  def ===(o) = o.to_s === "none"
  def <(o) = o.to_s < "b"
  def size = "none".size
end
class TrueClass
  def ==(o) = o.to_s == to_s
  def ===(o) = o.to_s == to_s
end
class FalseClass
  def ==(o)
    return nil if o == 0
    return "zero" if o == 1
    o.to_s == to_s
  end
  def !=(o) = o.to_s != to_s
end

def eq(a, b) = a == b
def ne(a, b) = a != b
def ql(a, b) = a.eql?(b)
def qq(a, b) = a === b
def name(x) = x ? "none" : nil
def int(x) = x ? 1 : nil
def flt(x) = x ? 1.5 : nil

# typed arguments, then boxed ones
p nil == :none, nil == "none", nil == 1, nil == nil
p true == "true", true == 1, false == "false", false == 0, false == 1
p eq(nil, :none), eq(nil, 1), eq(true, "true"), eq(false, 0), eq(false, 1), eq("a", "a"), eq(1, 2)
p nil != :none, nil != 1, true != "true", false != "false", false != 2
p ne(nil, :none), ne(nil, 1), ne(true, "true"), ne("a", "a")
p nil.eql?(:none), nil.eql?(1), ql(nil, :none), ql(nil, 1)
p nil === :none, nil === 1, true === "true", qq(nil, :none), qq(true, 1)

# a receiver that may be nil
p name(true) == "none", name(false) == "none", name(false) == "x"
p name(true) != "none", name(false) != "none", name(false) != "x"
p int(true) != 1, int(false) != 1, flt(true) != 1.5, flt(false) != 1.5
puts(name(false) != "none" ? "differs" : "same")

# a String that is never nil, under each name nil has too
def names(o)
  s = o.to_s
  [s == "ab", s != "ab", s.eql?("ab"), s === "ab", s < "b", s.size, "x" == s]
end
p names(:ab), names("b"), names(1)
puts(:ab.to_s == "ab" ? "yes" : "no")
puts "if" if :ab.to_s == "ab"
