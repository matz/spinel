# spinel: reject-subclass: a method defined under a condition only the run time decides is not answered for
# A boxed receiver that can hold the class whose singleton def is under a
# run-time condition lists that method whose branch never ran: refused.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
class D
  def self.pv = 1 if !$on
end
class E
  def ev = 2
end
def list(x) = x.public_methods(false)
p list(E.new)
p list(D)
