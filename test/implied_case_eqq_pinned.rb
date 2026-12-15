# a pinned object is matched by its own ===, `pinned === subject`, as a value
# pattern is: in an array, a hash or an alternation, as a predicate, with a
# block parameter, an answer that is no boolean, a subject that can be nil
class M; def ===(x) = x.nil? || x == 1; end
class N; def ===(x) = x == 4 ? :four : nil; end
class B; def ===(x, &b) = b ? b.call(x) : x == 3; end
class K
  #: (Integer?) -> bool
  def ===(x) = x.nil?
end
m, n, bb, k = M.new, N.new, B.new, K.new
p [(case 1; in ^m then :hit; else :miss; end), (case 2; in ^m then :hit; else :miss; end)]
p(case m; in ^m then :self; else :miss; end)
p(case [1, 2]; in [^m, _] then :arr; else :no; end)
p(case {k: 1}; in {k: ^m} then :hash; else :no; end)
p(case 5; in ^m | 5 then :alt; else :no; end)
p [(1 in ^m), (2 in ^m)]
p [(case 4; in ^n then :n; else :no; end), (case 1; in ^n then :n; else :no; end)]
p [(case 3; in ^bb then :b; else :no; end), (case 1; in ^(bb) then :b; else :no; end)]
@iv = m
p(case 1; in ^@iv then :iv; else :no; end)
begin
  2 => ^m
rescue NoMatchingPatternError => e
  p e.class
end
#: (Integer?, M, K) -> untyped
def f(v, m, k) = [(case v; in ^m then :m; else :-; end), (case v; in ^k then :k; else :-; end)]
p f(nil, m, k), f(1, m, k), f(2, m, k)
#: (Float?, M) -> Symbol
def g(v, m) = case v; in ^m then :m; else :-; end
p g(nil, m), g(1.0, m), g(2.5, m)

# a pin whose === is the program's runs once: the failed match's message
# reads the answer the match left, and names the pin as CRuby does; a pin
# of a builtin value keeps its message
class Loud
  def ===(x) = (puts "loud #{x}"; false)
end
ld = Loud.new
begin
  case [2, 0][0]
  in ^ld then p :x
  end
rescue NoMatchingPatternError => e
  p e.class
end
begin
  2 => ^ld
rescue NoMatchingPatternError => e
  p e.class
end
three = 3
begin
  2 => ^three
rescue NoMatchingPatternError => e
  p e.message
end
class Ctr
  attr_reader :n
  def initialize = @n = 0
  def ===(x) = (@n += 1; x == 1)
  def inspect = "#<Ctr>"
end
class EqOnly
  def ==(o) = o == 3
  def inspect = "#<EqOnly>"
end
ct = Ctr.new
eo = EqOnly.new
sv = [2, "s"][0]
[-> { 2 => ^ct }, -> { [2] => [^ct] }, -> { {a: 2} => {a: ^ct} }, -> { sv => ^ct },
 -> { [1, 2] => [^ct, ^ct] }, -> { 5 => ^eo }, -> { [5] => [^eo] }, -> { 2 => ^ct | ^eo }].each do |l|
  l.call
rescue NoMatchingPatternError => e
  p [e.message, ct.n]
end
