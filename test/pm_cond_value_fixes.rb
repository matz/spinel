def run(label)
  r = yield
  puts "#{label} => #{r.inspect}"
rescue Exception => e
  puts "#{label} => RAISE #{e.class}: #{e.message}"
end

class BadDK
  def deconstruct_keys(_keys)
    42
  end
end

class PolyDK
  def initialize(h)
    @h = h
  end

  def deconstruct_keys(_keys)
    @h
  end
end

class OtherDK
  def deconstruct_keys(_keys)
    {a: 7}
  end
end

class NullableDK
  def initialize(ok)
    @ok = ok
  end

  def deconstruct_keys(_keys)
    @ok ? {a: 1} : nil
  end
end

class Item
  attr_reader :v
  def initialize(v)
    @v = v
  end
  def ==(other)
    other.is_a?(Item) && @v == other.v
  end
end

class ValObj
  def initialize(n)
    @n = n
  end
end

class ValStr
  def initialize(n)
    @n = n
  end

  def to_str
    "hello"
  end
end

class SubStr < String; end

class ValStrPoly
  def initialize(v)
    @v = v
  end

  def to_str
    @v
  end
end

class ValStrDflt
  def initialize(s)
    @s = s
  end

  def to_str(sep = (GC.start; "-"))
    @s + sep + "end"
  end
end

# 1. Nested numeric 2D array (TY_INT_ARRAY_ARRAY / TY_FLOAT_ARRAY_ARRAY) & TY_OBJ_ARRAY
rows = [[10, 20], [30, 40]]
run("2d int hit")  { case rows; in [[10, 20], [30, x]]; x; else :miss; end }
run("2d int miss") { case rows; in [1, 2]; :bad; else :miss; end }
run("2d int len")  { case rows; in [a]; :bad; else :miss; end }

frows = [[1.5, 2.5]]
run("2d flt hit")  { case frows; in [[1.5, y]]; y; else :miss; end }
run("2d flt miss") { case frows; in [1.5]; :bad; else :miss; end }

items = [Item.new(1), Item.new(2)]
run("obj arr hit")  { case items; in [Item => a, Item => b]; [a.v, b.v]; else :miss; end }
run("obj arr miss") { case items; in [Integer, Integer]; :bad; else :miss; end }

# 2. Lambda side effect before nested array mismatch (reqs + posts) & class mismatch
arr = [1, 2]
run("lambda before nested") {
  log = []
  res = case arr
        in [->(x) { log << x; true }, [1]]
          :hit
        else
          :miss
        end
  [res, log]
}
run("lambda before class") {
  log = []
  res = case arr
        in [->(x) { log << x; true }, String]
          :hit
        else
          :miss
        end
  [res, log]
}

# 3. Regexp and Array patterns on non-string/non-array builtin types (Time, Class, IO)
t = Time.at(0)
run("time in re")   { case t; in /0/; :bad; else :miss; end }
run("time in arr")  { case t; in [1]; :bad; else :miss; end }
run("cls in re")    { case Integer; in /Int/; :bad; else :miss; end }
run("io in re")     { case $stdout; in /IO/; :bad; else :miss; end }
run("valobj in re") { v = ValObj.new(1); case v; in /val/; :bad; else :miss; end }
run("valstr hit")   { v = ValStr.new(1); case v; in /ell/; :hit; else :miss; end }
run("valstr miss")  { v = ValStr.new(1); case v; in /xyz/; :bad; else :miss; end }
run("substr hit")   { s = SubStr.new("hello"); case s; in /ell/; :hit; else :miss; end }
run("substr miss")  { s = SubStr.new("hello"); case s; in /xyz/; :bad; else :miss; end }
run("valstrp hit")  { v = ValStrPoly.new("hello"); case v; in /ell/; :hit; else :miss; end }
run("valstrp nil")  { v = ValStrPoly.new(nil); case v; in /ell/; :bad; else :miss; end }
run("valstrp bad")  {
  begin
    v = ValStrPoly.new(123)
    case v; in /ell/; :bad; else :miss; end
  rescue TypeError => e
    [e.class, e.message.include?("ValStrPoly#to_str gives Integer")]
  end
}
run("valstr dflt")  {
  v = ValStrDflt.new("a" * 30 + "b")
  case v; in /^a+b-end$/; :hit; else :miss; end
}

# 4. Typed primitive arrays with element sub-patterns (reqs + posts + rest + nils + shrink)
ia = [10, 20, 30, 40]
run("int arr req+post") { case ia; in [10, *mid, 40]; mid; else :miss; end }
run("int arr post miss") { case ia; in [10, *mid, 99]; :bad; else :miss; end }
ia_nil = [1, 2]; ia_nil[4] = 5
run("int arr nil gap") { case ia_nil; in [1, 2, nil, nil, 5]; :hit; else :miss; end }

fa = [1.0, 2.0, 3.0]
run("flt arr req+post") { case fa; in [1.0, *mid, 3.0]; mid; else :miss; end }
fa_nil = [1.0]; fa_nil[2] = 3.0
run("flt arr nil gap") { case fa_nil; in [1.0, nil, 3.0]; :hit; else :miss; end }

sa = ["aa", "bb", "cc"]
run("str arr req+post") { case sa; in [/a/, *mid, /c/]; mid; else :miss; end }
sa_nil = ["a"]; sa_nil[2] = "c"
run("str arr nil gap") { case sa_nil; in ["a", nil, "c"]; :hit; else :miss; end }
run("str arr shrink") {
  s2 = ["a", "b", "c"]
  case s2
  in [->(_) { s2.replace(["z"]); true }, *mid, "z", "z"]
    :hit
  else
    :miss
  end
}
run("int arr shrink") {
  a2 = [1, 2, 3]
  case a2
  in [->(_) { a2.replace([9]); true }, *mid, 9, 9]
    :hit
  else
    :miss
  end
}

# 5. Statically typed object deconstruct_keys (emit_pm_cond_hash_obj) + qualified patterns & short-circuiting
bad_o = BadDK.new
run("typed bad dk")   { case bad_o; in {a: 1} | {b: 2}; :bad; else :miss; end }
run("qual bad skip")  { case bad_o; in OtherDK[a: 1] | BadDK; :skipped; else :miss; end }
run("alt short bad")  { case bad_o; in BadDK | {a: 1}; :hit; else :miss; end }
poly_o = PolyDK.new({a: 7})
run("typed poly dk")  { case poly_o; in PolyDK[a: 7] | {b: 1}; :hit; else :miss; end }
run("qual poly miss") { case poly_o; in OtherDK[a: 7] | {b: 1}; :bad; else :miss; end }
run("alt short qual") { case poly_o; in PolyDK | OtherDK[a: 1]; :hit; else :miss; end }
poly_bad = PolyDK.new(99)
run("typed poly bad") { case poly_bad; in {a: 7} | {b: 1}; :bad; else :miss; end }
run("alt short pbad") { case poly_bad; in PolyDK | {a: 1}; :hit; else :miss; end }
nul_ok = NullableDK.new(true)
nul_bad = NullableDK.new(false)
run("nul dk hit")     { case nul_ok; in {a: 1}; :hit; else :miss; end }
run("nul dk nil")     { case nul_bad; in {a: 1}; :bad; else :miss; end }
run("nul dk alt nil") { case nul_bad; in {a: 1} | {b: 2}; :bad; else :miss; end }
run("nul dk short")   { case nul_bad; in NullableDK | {a: 1}; :hit; else :miss; end }

def unlink_and_gc(h)
  h.delete(:a)
  GC.start
  "helloworld"
end

def unlink_poly_and_gc(h)
  h.delete(:a)
  GC.start
  "foobar"
end

# 6. Typed hash & Time short-circuiting and GC rooting in emit_pm_cond_hash / emit_pm_hash_val_fetch_head
run("typed hash gc") {
  h = {a: "hello" + "world"}
  case h
  in {a: ^(unlink_and_gc(h))} | {b: 1}
    :hit
  else
    :miss
  end
}
run("hash alt short") {
  h = {a: 1}
  case h
  in Hash | {a: ->(_) { raise "boom" }}
    :hit
  else
    :miss
  end
}
run("time alt short") {
  case t
  in Time | {year: ->(_) { raise "boom" }}
    :hit
  else
    :miss
  end
}
run("nil time hash") {
  tn = ARGV.empty? ? nil : Time.at(0)
  case tn
  in {year: 1970}
    :bad
  else
    :miss
  end
}
run("nil time alt") {
  tn = ARGV.empty? ? nil : Time.at(0)
  case tn
  in Time | {year: 1970}
    :bad
  else
    :miss
  end
}
run("poly hash gc") {
  hp = {a: "foo" + "bar", n: 1}
  case hp
  in {a: ^(unlink_poly_and_gc(hp))} | {b: 1}
    :hit
  else
    :miss
  end
}
run("tms array pat") {
  tms = Process.times
  case tms
  in [Float => u, Float => s, Float => cu, Float => cs]
    [u >= 0.0, s >= 0.0, cu >= 0.0, cs >= 0.0]
  else
    :miss
  end
}
run("tms alt pat") {
  tms = Process.times
  case tms
  in [Float, Float, Float, Float] | [1]
    :hit
  else
    :miss
  end
}
run("md alt miss") {
  md = "a".match(/(a)/)
  case md
  in [1, 2] | [3, 4]
    :bad
  else
    :miss
  end
}
run("md alt hit") {
  md = "a".match(/(a)/)
  case md
  in [1, 2] | ["a"]
    :hit
  else
    :miss
  end
}
run("md hash alt") {
  md = "a".match(/(?<x>a)/)
  case md
  in {x: "z"} | {x: "a"}
    :hit
  else
    :miss
  end
}
run("md nil alt") {
  md = "a".match(/(z)/)
  case md
  in ["a"] | {x: "a"}
    :bad
  else
    :miss
  end
}
def boom_val
  raise "should not run"
end
run("hash alt shortcircuit") {
  h = {a: 1}
  case h
  in {a: (1 | ^([boom_val]))} | {b: 2}
    :hit
  else
    :miss
  end
}
run("int arr elem shortcircuit") {
  a = [2, 3]
  case a
  in [1, ^([boom_val])]
    :bad
  else
    :miss
  end
}
run("md nil shortcircuit") {
  md = "a".match(/(z)/)
  case md
  in [^([boom_val])]
    :bad
  else
    :miss
  end
}
run("dk qual shortcircuit") {
  obj = OtherDK.new
  case obj
  in PolyDK[a: ^([boom_val])]
    :bad
  else
    :miss
  end
}
run("re miss clears last match") {
  "abc" =~ /(a)/
  t = Time.at(0)
  res = case t; in /x/; :bad; else :miss; end
  [res, $~]
}
run("hash alt pin nomatch replay") {
  o = Item.new(1)
  h = {a: [Item.new(2), 3][0]}
  begin
    case h
    in {a: (^o | 3)}
      :bad
    end
  rescue NoMatchingPatternError => e
    e.class
  end
}
class CondDecon
  if false
    def deconstruct
      [1, "a"]
    end
  end
end
run("cond deconstruct empty alt") {
  c = CondDecon.new
  case c
  in [] | [1]
    :bad
  else
    :miss
  end
}
class SubHash < Hash; end
class HSDK
  def deconstruct_keys(_)
    h = SubHash.new
    h[:a] = 1
    h
  end
end
run("deconstruct_keys hash subclass single") {
  case HSDK.new
  in {a: 1}
    :hit
  else
    :miss
  end
}
run("deconstruct_keys hash subclass alt") {
  case HSDK.new
  in {b: 9} | {a: 1}
    :hit
  else
    :miss
  end
}
class DeconIvar
  def initialize(ok)
    @a = [1, 2] if ok
  end
  def deconstruct
    @a
  end
end
run("deconstruct nullable typed array single") {
  begin
    case DeconIvar.new(false)
    in [1, 2]
      :bad
    else
      :miss
    end
  rescue TypeError => e
    [e.class, e.message]
  end
}
run("deconstruct nullable typed array alt") {
  begin
    case DeconIvar.new(false)
    in [1, 2] | [3, 4]
      :bad
    else
      :miss
    end
  rescue TypeError => e
    [e.class, e.message]
  end
}
run("deconstruct nullable typed array ok") {
  case DeconIvar.new(true)
  in [1, 2] | [3, 4]
    :hit
  else
    :miss
  end
}
class ToStrNil; def to_str; nil; end; end
class ToStrInt; def to_str; 42; end; end
class ToStrArity; def to_str(x); x; end; end
class ToStrAlias; def h; "abc"; end; alias to_str h; end
class ValAttrStr; attr_reader :to_str; def initialize(n); @to_str = "attr1"; end; end
run("to_str nil clears last match") {
  "abc" =~ /(a)/
  r = case ToStrNil.new; in /x/; :hit; else :miss; end
  [r, $~]
}
run("to_str nullable nil clears last match") {
  "abc" =~ /(a)/
  v = ARGV.empty? ? nil : ToStrInt.new
  r = case v; in /x/; :hit; else :miss; end
  [r, $~]
}
run("to_str int raises TypeError keeps last match") {
  "abc" =~ /(a)/
  err = nil
  begin
    case ToStrInt.new; in /x/; :hit; else :miss; end
  rescue TypeError => e
    err = e.class
  end
  [err, $~&.[](0)]
}
run("to_str arity raises ArgumentError keeps last match") {
  "abc" =~ /(a)/
  err = nil
  begin
    case ToStrArity.new; in /x/; :hit; else :miss; end
  rescue ArgumentError => e
    err = e.class
  end
  [err, $~&.[](0)]
}
run("to_str alias hit and miss") {
  "xyz" =~ /(x)/
  r1 = case ToStrAlias.new; in /b/; :hit; else :miss; end
  m1 = $~&.[](0)
  r2 = case ToStrAlias.new; in /z/; :hit; else :miss; end
  [r1, m1, r2, $~]
}
run("val attr_reader to_str") {
  case ValAttrStr.new(1); in /attr1/; :hit; else :miss; end
}
run("int arr fwd mid-pat req") {
  a = [1, 2]
  box = [a, "s"]
  case a
  in [->(_) { box[0][1] = "z"; true }, "z"]
    :hit
  else
    :miss
  end
}
run("int arr fwd mid-pat post") {
  a = [1, 2]
  box = [a, "s"]
  case a
  in [->(_) { box[0][1] = "z"; true }, *mid, "z"]
    :hit
  else
    :miss
  end
}
run("int arr fwd pre-pat class and nested") {
  a = [1, 2]
  box = [a, "s"]
  box[0][1] = "z"
  r1 = case a; in [Integer, String]; :hit; else :miss; end
  box[0][1] = [9]
  r2 = case a; in [1, [9]]; :hit; else :miss; end
  [r1, r2]
}
run("int arr fwd bind capture and rest") {
  a = [1, 2, 3]
  box = [a, "s"]
  box[0][1] = "z"
  r1 = case a; in [1, String => s, 3]; s; else :miss; end
  r2 = case a; in [1, *mid, 3]; [mid.length, mid.empty?, mid[0]]; else :miss; end
  [r1, r2]
}
class EqZero
  def self.===(x); x == 0; end
end
EqZero === 1
run("int arr fwd class eqq") {
  a = [1, 2]
  box = [a, "s"]
  box[0][1] = "z"
  r1 = case a; in [1, EqZero]; :bad; else :miss; end
  r2 = case [1, 2]; in [1, String => s]; s; else :miss; end
  [r1, r2]
}
run("hash alt non-hash concrete types") {
  r1 = case [Item.new(1)]; in {a: 1} | [999]; :hit; else :miss; end
  r2 = case $stdout; in {a: 1} | Integer; :hit; else :miss; end
  r3 = case Process.times; in {utime: 999999.0} | [1]; :hit; else :miss; end
  r4 = case Process.times; in {utime: Float => u}; u >= 0.0; else :miss; end
  [r1, r2, r3, r4]
}
class ClassToStr
  def self.to_str; "abc"; end
end
class ClassToStrNil
  def self.to_str; nil; end
end
class ClassToStrBad
  def self.to_str; 42; end
end
run("class self.to_str regexp") {
  "x" =~ /(x)/
  r1 = case ClassToStr; in /abc/; :hit; else :miss; end
  m1 = $~&.[](0)
  r2 = case ClassToStrNil; in /abc/; :hit; else :miss; end
  m2 = $~
  "x" =~ /(x)/
  err = nil
  begin
    case ClassToStrBad; in /abc/; :hit; else :miss; end
  rescue TypeError => e
    err = e.class
  end
  err2 = nil
  begin
    /abc/ =~ ClassToStrNil
  rescue TypeError => e
    err2 = [e.class, e.message.include?("Class#to_str")]
  end
  [r1, m1, r2, m2, err, $~&.[](0), err2]
}
run("int and str keyed hash alt miss") {
  hi = {1 => 2}
  hs = {"a" => 1}
  r1 = case hi; in {a: 1} | {b: 2}; :bad; else :miss; end
  r2 = case hs; in {a: 1} | {b: 2}; :bad; else :miss; end
  r3 = case hi; in {a: 1}; :bad; else :miss; end
  [r1, r2, r3]
}
class QualSideEffect
  def self.===(x); $qual_log << x.class; true; end
end
run("qualifier evaluated on non-matching concrete types") {
  $qual_log = []
  r1 = case 1; in QualSideEffect[a: 1]; :bad; else :miss; end
  r2 = case 1; in QualSideEffect[1]; :bad; else :miss; end
  r3 = case [1]; in QualSideEffect[a: 1]; :bad; else :miss; end
  r4 = case({a: 1}); in QualSideEffect[1]; :bad; else :miss; end
  r5 = case Time.at(0); in QualSideEffect[1]; :bad; else :miss; end
  r6 = case $stdout; in QualSideEffect[a: 1]; :bad; else :miss; end
  hn = ARGV.empty? ? nil : {a: 1}
  r7 = case hn; in QualSideEffect[a: 1]; :bad; else :miss; end
  [r1, r2, r3, r4, r5, r6, r7, $qual_log]
}
class CondDeconPoly
  if false
    def deconstruct; [1, "a"]; end
  end
end
run("single-arm cond deconstruct and nil MatchData NilClass qual") {
  r1 = case CondDeconPoly.new; in []; :bad; else :miss; end
  md = "a".match(/(z)/)
  r2 = case md; in NilClass[]; :bad; else :miss; end
  r3 = case md; in NilClass[**nil]; :bad; else :miss; end
  a = [1, 2]; box = [a, "s"]
  r4 = case a; in [->(_) { box[0][1] = "z"; true }, String => s]; s; else :miss; end
  a2 = [1, 2]; box2 = [a2, "s"]
  r5 = case a2; in [->(_) { box2[0][1] = "z"; true }, *mid]; mid; else :miss; end
  [r1, r2, r3, r4, r5]
}
run("qualified find pattern on non-array and GC across ptr-array/hash") {
  $qual_log = []
  r1 = case 1; in Integer[*, 1, *]; :bad; else :miss; end
  r2 = case 1; in QualSideEffect[*, 1, *]; :bad; else :miss; end
  rows = [[10, 20], [30, 40]]
  r3 = case rows
       in [->(_) { GC.start; true }, [30, x]]
         x
       else
         :miss
       end
  hh = {a: 1, b: 2}
  hp = ARGV.empty? ? hh : 0
  r4 = case hp
       in {a: ->(_) { GC.start; true }, b: y}
         y
       else
         :miss
       end
  [r1, r2, $qual_log, r3, r4]
}
class NullDeconObj
  def deconstruct; raise "deconstruct on nil"; end
  def deconstruct_keys(_); raise "deconstruct_keys on nil"; end
end
NullDeconStruct = Struct.new(:x)
run("nullable obj/struct with NilClass/Object qualifier and obj-array case/in") {
  o = ARGV.empty? ? nil : NullDeconObj.new
  s = ARGV.empty? ? nil : NullDeconStruct.new(1)
  r1 = case o; in NilClass[1]; :bad; else :ok; end
  r2 = case o; in NilClass[a: 1]; :bad; else :ok; end
  r3 = case o; in Object[1]; :bad; else :ok; end
  r4 = case s; in NilClass[1]; :bad; else :ok; end
  r5 = case s; in NilClass[x: 1]; :bad; else :ok; end
  objs = [Item.new(10), Item.new(20)]
  r6 = case objs; in [a, b]; [a.v, b.v]; else :miss; end
  r7 = case objs; in [*, Item => it, *]; it.v; else :miss; end
  arr1 = [1, 2, 3]; last = 0
  case arr1
  in [->(_) { arr1 << "z"; arr1 << 42; true }, *_, w]
    last = w
  end
  arr2 = [1, 2, 3]; x = 0
  case arr2
  in [->(_) { arr2[0] = "z"; arr2[1] = 99; true }, y, _]
    x = y
  end
  [r1, r2, r3, r4, r5, r6, r7, last, x]
}
class ValPtOther; end
class ValPt
  def initialize(x, y); @x = x; @y = y; end
  def deconstruct; [@x, @y]; end
  def deconstruct_keys(_); {x: @x, y: @y}; end
end
class EqArr
  def self.===(x); x.is_a?(Array); end
end
class AltPt
  def deconstruct_keys(_); {x: 1}; end
end
run("value-type obj qual, nested alt qual/dk, shrunk *rest, and fwd EqArr") {
  p1 = ValPt.new(1, 2)
  r1 = case p1; in ValPtOther[x: 1]; :bad; else :ok; end
  r2 = case p1; in ValPtOther[1, 2]; :bad; else :ok; end
  $qual_log = []
  r3 = case p1; in QualSideEffect[x: 1]; :hit; else :miss; end
  r4 = case [AltPt.new]; in [{x: 1} | {y: 2}]; :hit; else :miss; end
  r5 = case [[1, 2]]; in [ValPtOther[1, 2] | [3, 4]]; :bad; else :miss; end
  r6 = case [{x: 1}]; in [ValPtOther[x: 1] | {y: 2}]; :bad; else :miss; end
  r7 = case [[1, 2]]; in [(ValPtOther[1, 2])]; :bad; else :miss; end
  a_sh = [1, 2, 3]
  r8 = case a_sh; in [->(_) { true }, ->(_) { a_sh.replace([9]); true }, *mid_sh]; mid_sh; else :miss; end
  _ = (EqArr === [1, "a"])
  a_eq = [1, 2]; box_eq = [a_eq, "s"]; box_eq[0][1] = [9]
  r9 = case a_eq; in [1, EqArr]; :hit; else :miss; end
  a_fw = [1, 2, 3]; box_fw = [a_fw, "s"]
  r10 = case a_fw; in [->(_) { box_fw[0][1] = "z"; true }, *mid_fw, 3]; mid_fw; else :miss; end
  [r1, r2, r3, $qual_log, r4, r5, r6, r7, r8, r9, r10]
}
class MutatorConst
  def self.===(_x)
    $mut_box[0][1] = "z"
    $mut_box[0] << "w"
    true
  end
end
run("const === mutator, ptr-array fwd *mid, and plain elem fwd bind") {
  a1 = [1, 2, 3]
  $mut_box = [a1, "s"]
  r1 = case a1; in [MutatorConst, *m1, "w"]; m1; else :miss; end
  a2 = [1, 2, 3]
  b2 = [a2, "s"]
  r2 = case a2; in [->(_) { b2[0][1] = "z"; true }, x2, 3]; x2; else :miss; end
  rows = [[1, 2], [3, 4]]
  br = [rows]
  r3 = case rows; in [->(_) { br[0][1] = "z"; true }, *mr]; mr; else :miss; end
  a4 = [1, 2, 3]; b4 = [a4, "s"]
  r4 = case a4; in [*lf, ->(_) { b4[0][1] = "z"; true }, xf, *rf]; [lf, xf, rf]; else :miss; end
  [r1, r2, r3, r4]
}
class SubArrMix < Array; end
def pm_unlink_and_gc(h, k)
  h.delete(k)
  GC.start
  "hello" + "world"
end
run("single-arm hash GC pin, SubArr rest, and Process.times closed hash patterns") {
  hs = {a: "hello" + "world"}
  r1 = case hs; in {a: ^(pm_unlink_and_gc(hs, :a))}; :hit; else :miss; end
  hsp = {a: "hello" + "world", b: 1}
  r2 = case hsp; in {a: ^(pm_unlink_and_gc(hsp, :a))}; :hit; else :miss; end
  sa = SubArrMix.new
  sa << 1 << "z" << 3
  r3 = case sa; in [_, *rest]; rest; else :miss; end
  t = Process.times
  r4 = case t; in {utime: Float, **nil}; :hit; else :miss; end
  r5 = case t; in {}; :hit; else :miss; end
  r6 = case t; in {utime: u, **rem}; [u.is_a?(Float), rem.keys.sort]; else :miss; end
  r7 = case t; in {bogus: _}; :hit; else :miss; end
  tms_c = Process.times
  r8 = case tms_c; in {utime: Float, **nil}; :hit; else :miss; end
  r9 = case tms_c; in {}; :hit; else :miss; end
  r10 = case tms_c; in {utime: u2, **rem2}; [u2.is_a?(Float), rem2.keys.sort]; else :miss; end
  r11 = case tms_c; in [*, Float => uf, *]; uf.is_a?(Float); else :miss; end
  r12 = case [tms_c]; in [[*, Float, *]]; :hit; else :miss; end
  r13 = case "ab".match(/(a)(b)/); in [*, "b", *]; :hit; else :miss; end
  r14 = case tms_c; in [*, Float, *] | [1]; :hit; else :miss; end
  [r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11, r12, r13, r14]
}
class HashSubGC < Hash; end
class HashSubHolder
  def deconstruct_keys(_keys)
    h = HashSubGC.new
    h[:a] = [1, 2, 3]
    h[:b] = "ok"
    h
  end
end
run("hash subclass multi-key slice and rest binding") {
  r1 = case HashSubHolder.new; in {a: [x, *mid], b: z}; [x, mid, z]; else :miss; end
  r2 = case HashSubHolder.new; in {a: [x2, *mid2], **rem}; [x2, mid2, rem[:b]]; else :miss; end
  [r1, r2]
}
