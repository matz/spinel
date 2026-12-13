# spinel: reject-subclass: a method defined under a condition only the run time decides is not answered for
# A boxed receiver that can hold a String lists the reopened String's
# conditional def whose branch never ran: refused.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
class String
  def shout = upcase if !$on
end
class E
  def ev = 2
end
def list(x) = x.public_methods(false)
p list(E.new)
p list("s").include?(:shout)
