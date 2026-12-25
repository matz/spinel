# private_instance_methods lists a method only once its branch has run (CRuby prints []).
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
class D
  private def pv = 1 if !$on
end
p D.private_instance_methods(false)
