# A reopened Array's conditional sum that did not run: a Float sum with a
# block keeps the compensated total of Array#sum.
class Array
  if ENV.fetch("SPINEL_TEST_UNSET_VAR", "on") == "off"
    def sum = :own
  end
end
p [1e16, 1.0, -1e16].sum { |x| x }
p [1e16, 1.0, -1e16].sum
p [0.1, 0.2, 0.3].sum { |x| x }
