# A computed `send` beside many top-level private defs calls Kernel#send
# when a class defines `__send__` on its instances or on the class.
def f0(a = 0) = a + 0; def f1(a = 0) = a + 1; def f2(a = 0) = a + 2; def f3(a = 0) = a + 3
def f4(a = 0) = a + 4; def f5(a = 0) = a + 5; def f6(a = 0) = a + 6; def f7(a = 0) = a + 7
def f8(a = 0) = a + 8; def f9(a = 0) = a + 9; def f10(a = 0) = a + 10; def f11(a = 0) = a + 11
def f12(a = 0) = a + 12; def f13(a = 0) = a + 13; def f14(a = 0) = a + 14; def f15(a = 0) = a + 15
def f16(a = 0) = a + 16; def f17(a = 0) = a + 17; def f18(a = 0) = a + 18; def f19(a = 0) = a + 19
def f20(a = 0) = a + 20; def f21(a = 0) = a + 21; def f22(a = 0) = a + 22; def f23(a = 0) = a + 23
def f24(a = 0) = a + 24; def f25(a = 0) = a + 25; def f26(a = 0) = a + 26; def f27(a = 0) = a + 27
def f28(a = 0) = a + 28; def f29(a = 0) = a + 29; def f30(a = 0) = a + 30; def f31(a = 0) = a + 31
def f32(a = 0) = a + 32; def f33(a = 0) = a + 33; def f34(a = 0) = a + 34; def f35(a = 0) = a + 35
def f36(a = 0) = a + 36; def f37(a = 0) = a + 37; def f38(a = 0) = a + 38; def f39(a = 0) = a + 39
def f40(a = 0) = a + 40; def f41(a = 0) = a + 41; def f42(a = 0) = a + 42; def f43(a = 0) = a + 43
def f44(a = 0) = a + 44; def f45(a = 0) = a + 45; def f46(a = 0) = a + 46; def f47(a = 0) = a + 47
def f48(a = 0) = a + 48; def f49(a = 0) = a + 49; def f50(a = 0) = a + 50; def f51(a = 0) = a + 51
def f52(a = 0) = a + 52; def f53(a = 0) = a + 53; def f54(a = 0) = a + 54; def f55(a = 0) = a + 55
def f56(a = 0) = a + 56; def f57(a = 0) = a + 57; def f58(a = 0) = a + 58; def f59(a = 0) = a + 59
def f60(a = 0) = a + 60; def f61(a = 0) = a + 61; def f62(a = 0) = a + 62; def f63(a = 0) = a + 63
def f64(a = 0) = a + 64; def f65(a = 0) = a + 65

class Item
  def __send__(name) = :override
end

class WithCm
  def self.__send__(name) = :cm_override
end

def item_send_1(s) = Item.new.send("f#{s}")
def item_send_2(s) = Item.new.send("f#{s}")
def item_dunder(s) = Item.new.__send__("f#{s}")
def item_public(s) = Item.new.public_send("f#{s}")

def cm_send_cls(s) = WithCm.send("f#{s}")
def cm_send_inst(s) = WithCm.new.send("f#{s}")
def cm_dunder(s) = WithCm.__send__("f#{s}")

p item_send_1("3")
p item_send_2("4")
p item_dunder("5")
p((item_public("6") rescue $!.class))

p cm_send_cls("7")
p cm_send_inst("8")
p cm_dunder("9")
