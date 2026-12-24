# A boxed receiver that can hold an instance of the class with the
# conditional def lists the method only once its branch has run (here it
# never runs, and CRuby prints [] too).
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
class D
  def pv = 1 if !$on
end
class E
  def ev = 2
end
def list(x) = x.public_methods(false)
p list(E.new)
p list(D.new)
