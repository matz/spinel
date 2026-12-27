# The method exists only if the branch ran, and respond_to? naming it
# answers so: false here, where the branch does not run.
class Shape
  if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def area = 1
  end
end
p Shape.new.respond_to?(:area)
