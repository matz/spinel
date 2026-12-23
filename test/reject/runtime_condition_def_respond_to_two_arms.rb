# spinel: reject-subclass: a method defined under a condition only the run time decides is not answered for
# Two defs of one name, each under a condition the run time decides, are
# lowered to one dispatcher; respond_to? answered true though neither branch
# ran (CRuby prints false): refused, as a lone conditional def is.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
class D
  def bar = 2 if !$on
  def bar = 3 if !$on
end
p D.new.respond_to?(:bar)
