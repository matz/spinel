# String attr/cvar/gvar/const assignments from boxed String/nil keep
# handle identity and nil, and storing a boxed non-String never calls #to_str.
class ToStrSpy
  attr_reader :calls
  def initialize
    @calls = 0
  end
  def to_str
    @calls += 1
    +"from_spy"
  end
end

class SlotAssignBox
  attr_accessor :tag
  @@cv = +"init_cv"
  def initialize
    @tag = +"init_iv"
  end
  def self.set_cv(xs)
    @@cv = xs[0]
    @@cv
  end
end

$str_slot_gv = +"init_gv"
def set_str_slot_gv(xs)
  $str_slot_gv = xs[0]
  $str_slot_gv
end

sb = SlotAssignBox.new
s_attr = +"attr_v"
sb.tag = [s_attr, 1][0]
s_attr << "!"
s_cv = +"cv_v"
cv_r = SlotAssignBox.set_cv([s_cv, 1])
s_cv << "!"
s_gv = +"gv_v"
gv_r = set_str_slot_gv([s_gv, 1])
s_gv << "!"
s_const = +"const_v"
SLOT_ASSIGN_CONST = [s_const, 1][0]
s_const << "!"
p [sb.tag, sb.tag.equal?(s_attr), cv_r, cv_r.equal?(s_cv), gv_r, gv_r.equal?(s_gv),
   SLOT_ASSIGN_CONST, SLOT_ASSIGN_CONST.equal?(s_const)]
sb.tag = [nil, 1][0]
p [sb.tag, SlotAssignBox.set_cv([nil, 1]), set_str_slot_gv([nil, 1])]

spy = ToStrSpy.new
spy_arr = [spy, 1]
sb.tag = spy_arr[0]
cv_spy = SlotAssignBox.set_cv(spy_arr)
gv_spy = set_str_slot_gv(spy_arr)
SLOT_ASSIGN_SPY_CONST = spy_arr[0]
p [sb.tag.equal?(spy), cv_spy.equal?(spy), gv_spy.equal?(spy), SLOT_ASSIGN_SPY_CONST.equal?(spy), spy.calls]
