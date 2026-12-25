# The arms of computed sends count as call sites of each small method they
# may reach. Forced inline, the methods below that only such sends call were
# copied into each send: 40 methods, 8 sends. `both` has a call of its own
# and keeps the forcing.
def arm0(a) = a
def arm1(a) = [a]
def arm2(a) = a.nil? ? 0 : a
def arm3(a) = a.to_s.size
def arm4(a) = a == 1 ? 2.5 : 7
def arm5(a) = a
def arm6(a) = [a]
def arm7(a) = a.nil? ? 0 : a
def arm8(a) = a.to_s.size
def arm9(a) = a == 1 ? 2.5 : 7
def arm10(a) = a
def arm11(a) = [a]
def arm12(a) = a.nil? ? 0 : a
def arm13(a) = a.to_s.size
def arm14(a) = a == 1 ? 2.5 : 7
def arm15(a) = a
def arm16(a) = [a]
def arm17(a) = a.nil? ? 0 : a
def arm18(a) = a.to_s.size
def arm19(a) = a == 1 ? 2.5 : 7
def arm20(a) = a
def arm21(a) = [a]
def arm22(a) = a.nil? ? 0 : a
def arm23(a) = a.to_s.size
def arm24(a) = a == 1 ? 2.5 : 7
def arm25(a) = a
def arm26(a) = [a]
def arm27(a) = a.nil? ? 0 : a
def arm28(a) = a.to_s.size
def arm29(a) = a == 1 ? 2.5 : 7
def arm30(a) = a
def arm31(a) = [a]
def arm32(a) = a.nil? ? 0 : a
def arm33(a) = a.to_s.size
def arm34(a) = a == 1 ? 2.5 : 7
def arm35(a) = a
def arm36(a) = [a]
def arm37(a) = a.nil? ? 0 : a
def arm38(a) = a.to_s.size
def arm39(a) = a == 1 ? 2.5 : 7
def both(a) = a.nil? ? 1 : 2
class Dog; end
NAMES = ["3mra", "11mra", "htob"]
p Dog.new.send(NAMES[ARGV.size + 0].reverse, 1).class
p Dog.new.send(NAMES[ARGV.size + 1].reverse, :q).class
p Dog.new.send(NAMES[ARGV.size + 2].reverse, nil).class
p Dog.new.send(NAMES[ARGV.size + 0].reverse, 1.5).class
p Dog.new.send(NAMES[ARGV.size + 1].reverse, [1]).class
p Dog.new.send(NAMES[ARGV.size + 2].reverse, "s").class
p Dog.new.send(NAMES[ARGV.size + 0].reverse, true).class
p Dog.new.send(NAMES[ARGV.size + 1].reverse, Dog.new).class
p both([3, "s", nil][ARGV.size])
