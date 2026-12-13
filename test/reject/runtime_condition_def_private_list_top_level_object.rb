# spinel: reject-subclass: a method defined under a condition only the run time decides is not answered for
# The same for an object of one class: its private_methods may list the
# top-level def whose branch never ran (CRuby prints false): refused.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
def extra = 1 if !$on
class A; end
p A.new.private_methods.include?(:extra)
