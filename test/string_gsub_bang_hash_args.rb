# gsub! on a shared String with a Hash replacement: the Hash's values and a
# pattern that runs code are evaluated once, in order, ahead of the frozen
# check.
$log = []
def m(x) = ($log << x; x.dup)

def run
  yield
rescue => e
  p e.class
ensure
  p $log
  $log = []
end

class Box
  def initialize(v) = @v = v
  def literal = (@v.gsub!(/b/, "b" => m("x")); p @v)
  def both = (@v.gsub!(m("b"), "b" => m("x")); p @v)
  def interp = (@v.gsub!(/#{m("b")}/, "b" => m("x")); p @v)
end

def shared
  s = +"abcb"
  t = s
  t << ""
  s
end

run { s = shared; s.gsub!(/b/, "b" => m("x")); p s }
run { s = shared; v = s.gsub!("b", "b" => m("x")); p v, s }
run { s = shared; s.gsub!(m("b"), "b" => m("x")); p s }
run { s = shared; v = s.gsub!(m("b"), ({ "b" => m("x") })); p v, s }
run { s = shared; s.gsub!(/b/, { "b" => m("x"), "c" => m("y") }); p s }
run { s = shared; v = s.gsub!(/#{m("b")}/, "b" => m("x")); p v, s }
run { s = shared; s.gsub!(/#{m("b")}/, { "b" => "#{m("x")}y" }); p s }
run { s = shared; s.freeze; s.gsub!(/b/, "b" => m("x")) }
run { s = shared; s.freeze; v = s.gsub!(m("b"), "b" => m("x")); p v }
run { s = shared; s.freeze; s.gsub!(/#{m("b")}/, "b" => m("x")) }
run { a = [shared]; a[5].gsub!(/b/, { "b" => m("x") }) }
run { a = [shared]; a[5].gsub!(m("b"), "b" => m("x")) }
run { Box.new(shared).literal }
run { Box.new(shared).both }
run { Box.new(shared).interp }
run { Box.new(shared.freeze).literal }
run { Box.new(shared.freeze).both }
run { Box.new(shared.freeze).interp }
run { a = [shared]; a[5].gsub!(/#{m("b")}/, "b" => m("x")) }
run { s = [shared][5]; s.gsub!(m("b"), "b" => m("x")) }

def once_kw_nm(a, i)  = a[i].gsub!(/#{m("b")}/o, "b" => m("x"))
def once_kw_mn(a, i)  = a[i].gsub!(/#{m("b")}/o, "b" => m("x"))
def once_str_nm(a, i) = a[i].gsub!(/#{m("b")}/o, m("x"))
def once_con_nm(a, i) = a[i].gsub!(/#{m("b")}/o, "x")

a = [shared]
once_kw_nm(a, 5) rescue nil; once_kw_nm(a, 0); p [:kw_nm, $log]; $log = []
once_kw_mn(a, 0); once_kw_mn(a, 5) rescue nil; p [:kw_mn, $log]; $log = []
once_str_nm(a, 5) rescue nil; once_str_nm(a, 0); p [:str_nm, $log]; $log = []
once_con_nm(a, 5) rescue nil; once_con_nm(a, 0); p [:con_nm, $log]; $log = []

[0, 1].each do |z|
  run { s = shared.freeze; s.gsub!(1 / z, "x"); nil }
  run { s = shared.freeze; s.gsub!("b", 1 / z); nil }
  run { s = shared.freeze; s.gsub!("b", "#{1 / z}"); nil }
  run { s = shared.freeze; s.gsub!(/#{1 / z}/, "x"); nil }
  run { s = shared.freeze; s.gsub!(1 / z, "b" => m("x")); nil }
  run { s = shared.freeze; s.gsub!(1 / z, m("x")); nil }
  run { s = shared.freeze; s.gsub!(m("b"), 1 / z); nil }
  run { s = shared.freeze; v = s.gsub!(1 / z, "x"); p v }
  run { s = shared.freeze; s.gsub!(1 % z, "x"); nil }
  run { a = [shared]; a[5].gsub!(1 / z, "x"); nil }
  run { s = shared; s.gsub!("b", "#{1 / z}"); p s }
end

# Rebinding the receiver slot while staging gsub! arguments still reads and
# mutates the captured receiver handle (including ivars rebound past the
# static rebind-desugar call depth).
class DeepRebind
  def initialize = @s = +"ab"
  def d4 = (@s = +"zz")
  def d3 = d4
  def d2 = d3
  def d1 = d2
  def stmt_hash
    @s = +"ab"; old = @s; old << ""
    @s.gsub!(/b/, "b" => d1)
    p [:deep_stmt_hash, old, @s]
  end
  def stmt_str
    @s = +"ab"; old = @s; old << ""
    @s.gsub!(/b/, d1)
    p [:deep_stmt_str, old, @s]
  end
  def val_hash
    @s = +"ab"; old = @s; old << ""
    v = @s.gsub!(/b/, "b" => d1)
    p [:deep_val_hash, v, old, @s]
  end
end

dr = DeepRebind.new
dr.stmt_hash
dr.stmt_str
dr.val_hash

s = +"ab"; old = s; old << ""; s.gsub!(/b/, "b" => (s = +"zz")); p [:local_stmt_hash, old, s]
s = +"ab"; old = s; old << ""; s.gsub!(/b/, (s = +"zz")); p [:local_stmt_str, old, s]

# Unset class variables, unset constants, and invalid Range literals raise
# before gsub!'s frozen check in both statement and value positions.
class UnsetArg
  UNSET_CONST = "b" if false
  def self.check
    @@pat = "b" if false
    @@rep = "x" if false
    run { s = shared.freeze; s.gsub!(@@pat, "x"); nil }
    run { s = shared.freeze; s.gsub!("b", @@rep); nil }
    run { s = shared.freeze; v = s.gsub!(@@pat, "x"); p v }
    run { s = shared.freeze; s.gsub!(UNSET_CONST, "x"); nil }
    run { s = shared.freeze; s.gsub!("a"..1, "x"); nil }
    run { s = shared.freeze; v = s.gsub!("a"..1, "x"); p v }
  end
end
UnsetArg.check

# A nested matching gsub! run while staging a Hash/keyword-Hash argument
# must not leak sp_re_sub_matched into a non-matching outer gsub!.
$other_gsub = shared
def touch_gsub = ($other_gsub.gsub!(/b/, "B"); "Q")

s = shared
v = s.gsub!(/zzz/, "zzz" => touch_gsub)
p [:re_kw_val, v, s, $other_gsub]

s = shared; $other_gsub = shared
v = s.gsub!("zzz", "zzz" => touch_gsub)
p [:str_kw_val, v, s, $other_gsub]

s = shared; $other_gsub = shared
v = s.gsub!(/zzz/, { "zzz" => touch_gsub })
p [:re_hash_val, v, s, $other_gsub]

s = shared; $other_gsub = shared
v = s.gsub!(/#{touch_gsub}zzz/, "zzz" => "Q")
p [:interp_kw_val, v, s, $other_gsub]
