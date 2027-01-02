# nil's === is the == the program gives NilClass, so a nil pattern asks it: in
# any?, all?, none?, one? and grep, in case and in a pattern match.
class NilClass
  def ==(other) = other.to_s == "none" || other == 3
end
class Blank
  def to_s = "none"
end
class Word < String; end

def pick(flag, value) = flag ? value : nil
NOTHING = pick(false, :some)

p [:none, "none"].any?(nil), [:none, 4].all?(nil), [:none, 3].all?(nil)
p [:none, 4].none?(nil), [:none, 4].one?(nil), [3, 3].any?(nil), [4, 4].any?(nil)
p [:none, 4, nil, 3].grep(nil), [:none, 4, nil, 3].grep_v(nil)
p [:none, :a].any?(NOTHING), ["none", "none"].all?(NOTHING), [:none, :a].grep(NOTHING)
p [1, :none, 2].slice_after(nil).to_a

p nil === :none, nil === 3, nil === 4, nil === nil, NOTHING === "none", NOTHING === :a

# a case of literal labels looks a String, a Symbol or a number up and asks
# nil's === of another object alone
def literal(x)
  case x
  when nil then :nil
  when 4 then :four
  else :other
  end
end
def held(x)
  case x
  when NOTHING then :nil
  when 4 then :four
  else :other
  end
end
def ranged(x)
  case x
  when nil, 8..9 then :nil
  else :other
  end
end
def match(x)
  case x
  in nil then :nil
  in [nil, true] then :pair
  in {a: nil} then :hash
  else :other
  end
end
def pinned(x)
  empty = nil
  case x
  in ^empty then :nil
  else :other
  end
end
[:none, "none", Word.new("none"), Blank.new, 3, 4, nil, [:none, true], { a: 3 }].each do |x|
  p [literal(x), held(x), ranged(x), match(x), pinned(x)]
end

def typed(x) = case x; when nil then 1; else 2; end
p typed(Blank.new)
def count(x) = case x; when nil, 8..9 then 1; else 2; end
def count_in(x) = case x; in nil then 1; else 2; end
p count(3), count(4), count(8), count_in(3), count_in(4)
found = [3, 4].find { |v| v > 5 }
p count(found), count_in(found)
