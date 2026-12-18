# `when obj` and `when <class value>` with a subject that can be nil call the
# === with the subject, nil included: an object's own === (untyped, or a
# Float), a class's own class method === through a class value
class M; def ===(x) = x.nil? || x == 1; end
class F; def ===(x) = x.nil? ? true : x > 1.5; end
class S; def ===(x) = x.to_s == ""; end
M1 = M.new
#: (Integer?) -> Symbol
def w(x) = case x; when M1 then :m; when 2 then :two; when nil then :nil; else :-; end
p w(nil), w(1), w(2), w(3)
#: (Float?) -> Symbol
def wf(x) = case x; when F.new then :f; else :-; end
p wf(nil), wf(1.0), wf(2.0)
#: (Integer?) -> Symbol
def ws(x)
  r = :-
  case x
  when S.new then r = :s
  when M1 then r = :m
  end
  r
end
p ws(nil), ws(1), ws(5)
#: (Integer?) -> untyped
def two(x) = [(case x; when M1 then :a; else :b; end), (case x; when M1 then :c; else :d; end)]
p two(nil), two(1)

class K
  #: (Integer?) -> bool
  def self.===(x) = x.nil?
end
class J
  def self.===(x) = x == 2
end
class L
  def self.===(x) = x.is_a?(String) && x.size > 2
end
#: (Integer?, Class) -> Symbol
def g(v, k) = case v; when k then :y; else :n; end
p g(nil, K), g(2, K), g(nil, J), g(2, J), g(3, J), g(2, Integer), g(nil, NilClass)
#: (String, Class) -> Symbol
def h(s, k) = case s; when k then :y; else :n; end
p h("abcd", L), h("ab", L), h("ab", String), h("ab", Integer)
v = [nil, 2][1]
p(case v when K then :k when J then :j else :- end)

# an Array[untyped] parameter takes an Array of any kind, as a call passes it
class ArrM
  #: (Array[untyped], ?Integer) -> bool
  def ===(x, n = 0) = x.size == 1 + n
end
am = ArrM.new
p(case [1]; when am then :hit; else :no; end)
p(case [1, 2]; when am then :hit; else :no; end)
p(case ["a"]; when am then :hit; else :no; end)
# ...and a pin or a boxed `when` passes it an Array it holds
p(case [[1]]; in [^am] then :pin; else :no; end)
p(case [[1, 2]]; in [^am] then :pin; else :no; end)
p(case [[1]]; in [*, ^am, *] then :find; else :no; end)
axs = [[1], 0]
p(case axs[0]; when am then :w; else :no; end)
# an element of a typed Array is passed only where the parameter takes its type,
# as a typed subject is
p(case [5]; in [^am] then :pin; else :no; end)
# with no annotation the matcher takes any boxed value
ax0 = axs[1]
class AnyM
  def ===(a) = a == 0 || a == [1]
end
anym = AnyM.new
p(case ax0; when anym then :w; else :no; end)
p(case axs[0]; when anym then :w; else :no; end)
p(case [ax0]; in [^anym] then :pin; else :no; end)
