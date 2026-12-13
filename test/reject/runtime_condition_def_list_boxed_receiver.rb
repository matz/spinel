# spinel: reject-subclass: a method defined under a condition only the run time decides is not answered for
# A boxed receiver that can hold an instance of the class with the
# conditional def lists a method whose branch never ran (CRuby prints []): refused.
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
