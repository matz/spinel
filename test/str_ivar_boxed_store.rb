# spinel: not-cruby
# spinel: needs-rbs-parser
# Value-position String ivar store from boxed values preserves String handle
# identity, maps nil to nil, and raises TypeError for non-String values.

class PlainObj
end

class BoxedIvarStore
  attr_reader :name #: String
  def initialize
    @name = +"init"
  end
  # @rbs (untyped) -> String?
  def set(v)
    r = (@name = v)
    r
  end
end

bi = BoxedIvarStore.new
s1 = +"direct"
r1 = bi.set(s1)
p [r1, bi.name, bi.name.equal?(s1)]
s1 << "!"
p bi.name

p bi.set(nil)

begin
  bi.set(PlainObj.new)
  p [:unexpected, bi.name]
rescue TypeError
  p :ivar_type_error
end
