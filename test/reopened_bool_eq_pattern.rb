# The == the program gives TrueClass and NilClass is asked by a true pattern on an
# Array of numbers and by the nil of a splat in a `when`; an === it gives them is
# asked from where its def has run.
def kind(x) = case x; when nil then :nil; when true then :true; else :other; end
def kind_in(x) = case x; in nil then :nil; in true then :true; else :other; end
def kinds = ["", :yes, 3, nil, true, false].map { |x| [kind(x), kind_in(x)] }
def quantified(x) = [[x].none?(true), [x].any?(true), [x, 3].all?(true), [x].one?(true)]
def splat(x, list) = case x; when *list then 1; else 2; end

p kinds
class TrueClass
  def ==(o) = o == 3
end
class NilClass
  def ==(o) = o == 3
end
p quantified(3), quantified(4), [3, 4].any?(true), [3, 3].all?(true), [4].none?(true)
p splat(3, [nil, 5]), splat(4, [nil, 5]), splat(3, [nil]), splat(3, [:a, nil]), splat(5, [nil, 5])
p kinds
class TrueClass
  def ===(o) = o == :yes
end
class NilClass
  def ===(o) = o.to_s.empty?
end
p kinds
p ["", 1].any?(nil), [:yes, 2].grep(true), ["a", "", "b"].slice_after(nil).to_a
