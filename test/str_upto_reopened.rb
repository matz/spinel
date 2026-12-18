# A program's own String#upto answers the call, on a literal, on a local
# and on the String a typed find answers: the Range walk the compiler
# makes of a builtin upto is not it.
class String
  def upto(t)
    yield "custom #{self}-#{t}"
    :mine
  end
end

def first_with(a, i) = a.find { |s| s.start_with?(i) }

def plat(from, to)
  r = from.upto(to) { |x| puts x }
  p r
end

plat(first_with(["ab", "cd"], "a"), "ad")
s = "aa"
p(s.upto("ac") { |x| puts x })
p("ba".upto("bc") { |x| puts x })
