# spinel: reject-subclass: a method defined under a condition only the run time decides is not answered for
# A def under a run-time condition at the top level is Object's private
# method, on every object's chain: a boxed receiver's private_methods may
# list it whose branch never ran (CRuby prints false twice): refused.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
def extra = 1 if !$on
class A; end
class B; end
def list(x) = x.private_methods.include?(:extra)
p list(A.new)
p list(B.new)
