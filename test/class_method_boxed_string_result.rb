# spinel: needs-rbs-parser
# Sibling and single-implementation class-method calls returning poly String
#    consumed as a handle.
class SibStrBase
  def self.raw(flag)
    flag ? +"sib" : 123
  end
  # @rbs () -> String
  def self.take_raw
    raw(true)
  end
  def self.run_sibling
    s = take_raw
    s << "!"
    s
  end
end

class SibStrSub < SibStrBase
end

p SibStrBase.run_sibling
p SibStrSub.run_sibling
sib_cls = SibStrSub.new
s_single = sib_cls.class.take_raw
s_single << "?"
p s_single
