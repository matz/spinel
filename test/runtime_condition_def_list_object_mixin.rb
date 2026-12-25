# A lone def under a run-time condition in a module mixed into Object: a
# list of another class's methods names it only once its branch has run.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
module M
  def mm = 1 if !$on
end
class Object
  include M
end
class Other; end
p Other.instance_methods.include?(:mm)
