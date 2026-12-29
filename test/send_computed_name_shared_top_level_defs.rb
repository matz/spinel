# Sends of a computed name in a program of many top-level defs, which the
# sites of the same argument types share: a class's own method or
# attribute is still found first, and a class receiver, a missing name, a private
# def for public_send and the order of evaluation are as for one site.
def f0(a = 0) = a + 0
def f1(a = 0) = a + 1
def f2(a = 0) = a + 2
def f3(a = 0) = a + 3
def f4(a = 0) = a + 4
def f5(a = 0) = a + 5
def f6(a = 0) = a + 6
def f7(a = 0) = a + 7
def f8(a = 0) = a + 8
def f9(a = 0) = a + 9
def f10(a = 0) = a + 10
def f11(a = 0) = a + 11
def f12(a = 0) = a + 12
def f13(a = 0) = a + 13
def f14(a = 0) = a + 14
def f15(a = 0) = a + 15
def f16(a = 0) = a + 16
def f17(a = 0) = a + 17
def f18(a = 0) = a + 18
def f19(a = 0) = a + 19
def f20(a = 0) = a + 20
def f21(a = 0) = a + 21
def f22(a = 0) = a + 22
def f23(a = 0) = a + 23
def f24(a = 0) = a + 24
def f25(a = 0) = a + 25
def f26(a = 0) = a + 26
def f27(a = 0) = a + 27
def f28(a = 0) = a + 28
def f29(a = 0) = a + 29
def f30(a = 0) = a + 30
def f31(a = 0) = a + 31
def f32(a = 0) = a + 32
def f33(a = 0) = a + 33
def f34(a = 0) = a + 34
def f35(a = 0) = a + 35
def f36(a = 0) = a + 36
def f37(a = 0) = a + 37
def f38(a = 0) = a + 38
def f39(a = 0) = a + 39
def f40(a = 0) = a + 40
def f41(a = 0) = a + 41
def f42(a = 0) = a + 42
def f43(a = 0) = a + 43
def f44(a = 0) = a + 44
def f45(a = 0) = a + 45
def f46(a = 0) = a + 46
def f47(a = 0) = a + 47
def f48(a = 0) = a + 48
def f49(a = 0) = a + 49
def f50(a = 0) = a + 50
def f51(a = 0) = a + 51
def f52(a = 0) = a + 52
def f53(a = 0) = a + 53
def f54(a = 0) = a + 54
def f55(a = 0) = a + 55
def f56(a = 0) = a + 56
def f57(a = 0) = a + 57
def f58(a = 0) = a + 58
def f59(a = 0) = a + 59
def f60(a = 0) = a + 60
def f61(a = 0) = a + 61
def f62(a = 0) = a + 62
def f63(a = 0) = a + 63
def f64(a = 0) = a + 64
def f65(a = 0) = a + 65
def rest(*x) = [:rest, x.size]
def pair(a, b = a) = [a, b]
def fail_with(a) = raise(ArgumentError, "fail #{a}")
def nested(a)
  Item.new.send("tser".reverse, a, a)
ensure
  $seen += 100
end
def where(a) = [__method__, a]
$seen = 0
def note(a)
  $seen += a
  nil
end

class Item
  attr_accessor :size
  def own(a) = [:own, a]
  def f7(a) = [:item, a]
end
class Part < Item
  def f8(a) = [:part, a]
end
class Bare; end

def on_item(n) = Item.new.send(n.reverse, 1)
def on_item2(n) = Item.new.send(n.reverse, 2)
def on_part(n) = Part.new.__send__(n.reverse, 1)
def on_bare(n) = Bare.new.send(n.reverse, 1)
def on_class(n) = Item.send(n.reverse.to_sym, 1)
def on_public(n) = Item.new.public_send(n.reverse, 1)
def no_args(n) = Item.new.send(n.reverse)
def text_arg(n, s) = Item.new.send(n.reverse, s)
def ordered(n)
  (print "r "; Item.new).send((print "n "; n.reverse), (print "a\n"; 5))
end

def try
  p yield
rescue NoMethodError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

%w[f3 f7 f8 f9 f65 rest pair own fail_with nested where note missing].each do |n|
  r = n.reverse
  try { on_item(r) }
  try { on_item2(r) }
  try { on_part(r) }
  try { on_bare(r) }
  try { on_class(r) }
  p((on_public(r) rescue $!.class))
end
try { no_args("f5".reverse) }
try { no_args("rest".reverse) }
try { text_arg("pair".reverse, "x") }
try { ordered("pair".reverse) }
p $seen

# an argument count few of the shared defs take, a def made public, and a
# send in a method that nothing calls
class Other; end
def shared_open(a) = [:open, a]
public :shared_open
def two_args(n) = Other.new.send(n.reverse, 1, 2)
def on_open(n) = Other.new.public_send(n.reverse, 3)
def never_called(n) = Other.new.send(n.reverse, 4)
try { two_args("pair".reverse) }
try { two_args("rest".reverse) }
try { two_args("missing".reverse) }
try { on_open("shared_open".reverse) }
try { on_open("missing".reverse) }

# a def that has not run yet, and one that is defined again
class Early
  def go = send(:shared_late, 2)
end
def early(n) = Early.new.send(n.reverse, 1)
def early_class(n) = Early.send(n.reverse, 1)
def again(a) = [:old, a]
try { early("shared_late".reverse) rescue $!.class }
try { early("again".reverse) }
try { early_class("again".reverse) }
def shared_late(a) = [:late, a]
def again(a) = "new"
try { early("shared_late".reverse) }
try { Early.new.go }
try { early("again".reverse) }
try { early_class("again".reverse) }

# a yielding receiver hoisted once for the shared top-level helper arm and class arms
def via_yield(n) = (yield).send(n.reverse)
def via_yield_arg(n, a) = (yield).send(n.reverse, a)
def via_yield_bare(n) = (yield).send(n.reverse)
def bare_no_args(n) = Bare.new.send(n.reverse)
def via_yield_both(n) = (yield).send(n.reverse, yield)
class Box
  def own(a = 0) = [:box_own, a]
end
def box_no_args(n) = Box.new.send(n.reverse)
def box_one_arg(n, a) = Box.new.send(n.reverse, a)
yn = 0
try { via_yield("f3".reverse) { yn += 1; Box.new } }
p yn
try { via_yield("own".reverse) { yn += 1; Box.new } }
p yn
try { box_no_args("f4".reverse) }
ym = 0
try { via_yield_arg("f5".reverse, 10) { ym += 1; Box.new } }
p ym
try { via_yield_arg("own".reverse, 20) { ym += 1; Box.new } }
p ym
try { via_yield_arg("pair".reverse, 7) { ym += 1; Box.new } }
p ym
try { box_one_arg("f6".reverse, 10) }
yb = 0
try { via_yield_bare("f9".reverse) { yb += 1; Bare.new } }
p yb
try { bare_no_args("f10".reverse) }
yc = 0
try { via_yield_both("f11".reverse) { yc += 1; yc == 1 ? Box.new : 100 } }
p yc
