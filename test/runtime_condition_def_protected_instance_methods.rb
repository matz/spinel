# protected_instance_methods lists a method only once its branch has run (CRuby prints []).
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
class D
  protected def pt = 1 if !$on
end
p D.protected_instance_methods(false)
