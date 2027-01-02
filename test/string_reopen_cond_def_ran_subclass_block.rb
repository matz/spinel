# A reopened String's conditional def that ran, beside a subclass's own def:
# the call with a block runs the reopened def, not the builtin walk.
class String
  if ENV.fetch("SPINEL_TEST_UNSET_VAR", "on") == "on"
    def each_byte = :own
  end
end
class Sub < String
  def each_byte = :sub
end
p "xy".each_byte { |c| c }
p "xy".each_byte
p Sub.new("a").each_byte
s = ["ab", Sub.new("c")][0]
p s.each_byte { |c| c }
