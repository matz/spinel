# Const[...] and Const[k: ...] ask the constant about an Array, Hash, Time or
# MatchData subject too; it was dropped, so `[0, 1] in String[0, 1]` matched.
# typed subjects, qualified patterns
p((case [0, 1]; in String[0, 1] then 1 else 0 end), (case [0, 1]; in Array[0, 1] then 1 else 0 end))
p((case ["a"]; in Hash["a"] then 1 else 0 end), (case ["a"]; in Object["a"] then 1 else 0 end), (case ["a"]; in Enumerable["a"] then 1 else 0 end))
p((case [1.5, 2.5]; in Integer[Float, *] then 1 else 0 end), (case [1.5, 2.5]; in Array[Float => f, *r] then [f, r] else 0 end))
p((case [1, "a"]; in String[1, "a"] then 1 else 0 end), (case [1, "a"]; in Array[1, String => q2] then q2 else 0 end))
p((case {a: 1}; in Array[a: 1] then 1 else 0 end), (case {a: 1}; in Hash[a: Integer => n] then n else 0 end))
p((case {a: 1, b: "x"}; in String[a: 1] then 1 else 0 end), (case {a: 1, b: "x"}; in Hash[a: 1, **r] then r else 0 end))
p((case {"k" => 1}; in Hash[] then 1 else 0 end), (case({}); in Array[] then 1 else 0 end), (case []; in Hash[] then 1 else 0 end), (case []; in Array[] then 1 else 0 end))
# one-line forms
p(([0, 1] in String[0, 1]), ([0, 1] in Array[0, 1]), ({a: 1} in String[a: 1]), ({a: 1} in Hash[a: 1]))
p(([1, "a"] in String[1, "a"]), ([1, "a"] in Array[1, "a"]), ({a: 1, b: "x"} in Array[a: 1]))
# find pattern
p((case [1, 2, 3]; in String[*, 2, *] then 1 else 0 end), (case [1, 2, 3]; in Array[*, 2, *post] then post else 0 end), ([1, 2] in Hash[*, 2, *]))
# nested, captured
p((case [[1, 2], 3]; in [String[1, 2], 3] then 1; in [Array[1, 2] => a, 3] then a end))
p((case {k: [1]}; in {k: String[1]} then 1; in {k: Array[1]} then 2 end), (case {k: {z: 1}}; in {k: Array[z: 1]} then 1; in {k: Hash[z: 1]} then 2 end))
p((case [1, 2]; in String[1, 2] => q then 1; in Array[1, 2] => q then q end))
p((case [1, 2]; in {a: 1} then 1; in {b: 2} | [2, 2] then 2; in [1, _] | {a: 1} then 3 end))
# guards
x = 3
p((case [1, 2]; in String[1, 2] if x == 3 then 1; in Array[1, 2] if x == 4 then 2; in Array[1, 2] unless x == 4 then 3 end))
begin
  case [1, 2]
  in String[1, 2] then p 1
  end
rescue NoMatchingPatternError => e
  p e.class, e.message
end
begin
  {a: 1} => String[a: 1]
rescue NoMatchingPatternError => e
  p e.class, e.message
end
begin
  [1, 2] => Hash[1, 2]
rescue NoMatchingPatternError => e
  p e.class, e.message
end
S = Struct.new(:a, :b)
s = S.new(1, 2)
p((case Time.at(0).utc; in Hash[year: 1970] then 1; in Time[year: 1970] then 2 end), (Time.at(0).utc in Time[year: 1970]), (Time.at(0).utc in String[year: 1970]))
m = "ab".match(/(?<x>a)(b)?/)
p((case m; in MatchData[x: "a"] then 1 end), (case m; in String[x: "a"] then 1 else 0 end))
p((case m; in String["a"] then 1; in MatchData["a"] then 2; else 3 end))
p((m in MatchData[x: "a"]), (m in Hash[x: "a"]), (m in {x: "b"} | {x: "a"}))
n = "zz".match(/(?<x>a)/)
p((case n; in MatchData[x: "a"] then 1; in nil then 2 end), (n in MatchData[x:]))
t = Time.utc(2020, 2, 3)
p((case t; in Time[year: 2021] then 1; in Hash[year: 2020] then 2; in Comparable[year:, month: 2] then year end))
def cq(v)
  case v
  in String[1, 2] then :s
  in Array[1, 2] then :a
  in Hash[a: 1] then :h
  in Array[a: 1] then :ah
  in Time[year:] then year
  else :none
  end
end
p cq([1, 2]), cq({a: 1}), cq(5), cq("x"), cq(nil), cq(Time.utc(1999))
module Pair; def self.===(o) = o.size == 2; end
p((case [1, 2]; in Pair[1, 2] then 1; else 0 end), (case [1, 2, 3]; in Pair[1, *] then 1; else 0 end), (case({a: 1, b: 2}); in Pair[a: 1] then 1; else 0 end))
h = {name: "x", tags: ["a", "b"]}
case h
in {name: String => nm, tags: Hash["a", *]} then p 1
in {name: String => nm, tags: Array["a", *rest]} then p nm, rest
end

# no value sub-pattern is asked once the constant has answered false
class Neg; def self.===(o) = (puts "neg"; false); end
class Ask; def self.===(o) = (puts "ask #{o.inspect}"; true); end
hh = {a: 1, b: "x"}
p((hh in Neg[a: Ask]))
p((hh in Hash[a: Ask]))
p((hh in Array[a: Ask]))
gg = {a: 1}
p((gg in Neg[a: Ask]))
p((gg in Hash[a: Ask]))
case hh
in Neg[a: Ask] then p 1
in Array[a: Ask] then p 2
in Hash[a: Ask, b: String] then p 3
end
case hh
in Neg[a: Ask] | Hash[b: Ask] then p 4
end
def asks(h)
  h => Neg[a: Ask]
rescue NoMatchingPatternError
  p :nope
end
asks({a: 1, b: nil})
tt = Time.at(0)
p((tt in Neg[year: Ask]))
case tt
in Neg[year: Ask] then p 5
in Time[year: Integer] then p 6
end
md = "k=v".match(/(?<k>\w)=(?<v>\w)/)
p((md in Neg[k: Ask]), (md in Neg[Ask, Ask]), (md in MatchData[k: Ask]))
