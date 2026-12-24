# A class that includes a module whose method is defined under a condition:
# its list of methods names the method only once its branch has run.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?
module M
  def mm = 1 if !$on
end
class Inc
  include M
end
p Inc.new.methods.include?(:mm)
