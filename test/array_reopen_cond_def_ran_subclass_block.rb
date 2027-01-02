# A reopened Array's conditional def that ran, beside a subclass's own def:
# the call with a block runs the reopened def, not the builtin.
class Array
  if ENV.fetch("SPINEL_TEST_UNSET_VAR", "on") == "on"
    def sum = :own
  end
end
class Sub < Array
  def sum = :sub
end
p [1, 2].sum { |x| x * 10 }
p [1, 2].sum
a = [[1, 2], Sub.new][0]
p a.sum { |x| x * 10 }
p [[1, 2], Sub.new][1].sum
