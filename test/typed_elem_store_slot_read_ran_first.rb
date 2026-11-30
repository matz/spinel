# A String variable read that an Array store takes as an argument is the
# String it read: a later argument that rebinds the variable leaves the
# stored element as it was, and the element is the same object.
class Box
  def initialize = (@s = +"old"; @a = ["x"])
  def push_typed = (a = ["x"]; a.push(@s, (@s = +"p2"; "w")); a)
  def push_ivar_arr = (@a.push(@s, (@s = +"p3"; "w")); @a)
  def push_mut = (a = ["x"]; a.push(@s, (@s << "!"; "w")); a)
  def push_call = (a = ["x"]; a.push(@s, swap); a)
  def swap = (@s = +"sw"; "w")
  def unshift_typed = (a = ["x"]; a.unshift(@s, (@s = +"u2"; "w")); a)
  def insert_typed = (a = ["x"]; a.insert(1, @s, (@s = +"i2"; "w")); a)
  def ident = (a = ["x"]; o = @s; a.push(@s, (@s = +"p4"; "w")); a[1].equal?(o))
  def ident_mut = (a = ["x"]; o = @s; a.push(@s, (@s = +"p"; "w")); a[1] << "!"; [o, @s, a])
  def two = (a = ["x"]; b = ["y"]; a.push(@s, (@s = +"t1"; "w")); b.push(@s, (@s = +"t2"; "v")); [a, b, @s])
  def blk = (a = ["x"]; [1, 2].each { |i| a.push(@s, (@s = +"b#{i}"; "w")) }; a)
  def nested = (a = ["x"]; a.push(@s, (a.push(@s, (@s = +"n2"; "i")); "w")); a)
  def tail(a) = a.push(@s, (@s = +"tl"; "w"))
end
b = Box.new
p b.push_typed
p Box.new.push_ivar_arr
p Box.new.push_mut
p Box.new.push_call
p Box.new.unshift_typed
p Box.new.insert_typed
p Box.new.ident
p Box.new.ident_mut
p Box.new.two
p Box.new.blk
p Box.new.nested
p Box.new.tail(["x"])
$g = +"g0"
def gpush = (a = ["x"]; a.push($g, ($g = +"g1"; "w")); a)
p gpush
class C
  @@c = +"c0"
  def self.cpush = (a = ["x"]; a.push(@@c, (@@c = +"c1"; "w")); a)
end
p C.cpush
