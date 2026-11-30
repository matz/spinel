# A class-body macro after a call of a method whose calls run deep: the
# record follows the methods a call may run, one name to the next, past 64
# of them. When none of them defines, the macro after the call is
# expanded. Here `declare` runs 80 methods, each calling the next, and the
# last writes the class's list.
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { name.to_s }
  end
end
class Todo
  extend Macros
  def self.declare(n) = step1(n)
  def self.step1(n) = step2(n)
  def self.step2(n) = step3(n)
  def self.step3(n) = step4(n)
  def self.step4(n) = step5(n)
  def self.step5(n) = step6(n)
  def self.step6(n) = step7(n)
  def self.step7(n) = step8(n)
  def self.step8(n) = step9(n)
  def self.step9(n) = step10(n)
  def self.step10(n) = step11(n)
  def self.step11(n) = step12(n)
  def self.step12(n) = step13(n)
  def self.step13(n) = step14(n)
  def self.step14(n) = step15(n)
  def self.step15(n) = step16(n)
  def self.step16(n) = step17(n)
  def self.step17(n) = step18(n)
  def self.step18(n) = step19(n)
  def self.step19(n) = step20(n)
  def self.step20(n) = step21(n)
  def self.step21(n) = step22(n)
  def self.step22(n) = step23(n)
  def self.step23(n) = step24(n)
  def self.step24(n) = step25(n)
  def self.step25(n) = step26(n)
  def self.step26(n) = step27(n)
  def self.step27(n) = step28(n)
  def self.step28(n) = step29(n)
  def self.step29(n) = step30(n)
  def self.step30(n) = step31(n)
  def self.step31(n) = step32(n)
  def self.step32(n) = step33(n)
  def self.step33(n) = step34(n)
  def self.step34(n) = step35(n)
  def self.step35(n) = step36(n)
  def self.step36(n) = step37(n)
  def self.step37(n) = step38(n)
  def self.step38(n) = step39(n)
  def self.step39(n) = step40(n)
  def self.step40(n) = step41(n)
  def self.step41(n) = step42(n)
  def self.step42(n) = step43(n)
  def self.step43(n) = step44(n)
  def self.step44(n) = step45(n)
  def self.step45(n) = step46(n)
  def self.step46(n) = step47(n)
  def self.step47(n) = step48(n)
  def self.step48(n) = step49(n)
  def self.step49(n) = step50(n)
  def self.step50(n) = step51(n)
  def self.step51(n) = step52(n)
  def self.step52(n) = step53(n)
  def self.step53(n) = step54(n)
  def self.step54(n) = step55(n)
  def self.step55(n) = step56(n)
  def self.step56(n) = step57(n)
  def self.step57(n) = step58(n)
  def self.step58(n) = step59(n)
  def self.step59(n) = step60(n)
  def self.step60(n) = step61(n)
  def self.step61(n) = step62(n)
  def self.step62(n) = step63(n)
  def self.step63(n) = step64(n)
  def self.step64(n) = step65(n)
  def self.step65(n) = step66(n)
  def self.step66(n) = step67(n)
  def self.step67(n) = step68(n)
  def self.step68(n) = step69(n)
  def self.step69(n) = step70(n)
  def self.step70(n) = step71(n)
  def self.step71(n) = step72(n)
  def self.step72(n) = step73(n)
  def self.step73(n) = step74(n)
  def self.step74(n) = step75(n)
  def self.step75(n) = step76(n)
  def self.step76(n) = step77(n)
  def self.step77(n) = step78(n)
  def self.step78(n) = step79(n)
  def self.step79(n) = step80(n)
  def self.step80(n) = (@names ||= []) << n
  def self.names = @names
  attribute :title
  attribute :body
end
t = Todo.new
p t.title
p t.body
p Todo.names
