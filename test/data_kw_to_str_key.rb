# A Data keyword key may be an object that defines to_str, as CRuby's rb_check_id takes it; a Struct's may not
def t(l); r = yield; puts "#{l}: #{r.inspect.gsub(/0x\h+/, "0xX")}"; rescue Exception => e; puts "#{l}: #{e.class}: #{e.message.gsub(/0x\h+/, "0xX")}"; end
P = Data.define(:x, :y)
S = Struct.new(:x, :y, keyword_init: true)
S2 = Struct.new(:x, :y)
class K; def to_str = "x"; end
class N; end
k = K.new
h = {k => 1, y: 2}
t(__LINE__) { P.new(**h) }
t(__LINE__) { P.new(h) }
t(__LINE__) { P.new({"x" => 1, "y" => 2}) }
t(__LINE__) { P.new("x" => 1, "y" => 2) }
t(__LINE__) { P.new({x: 1, "y" => 2}) }
t(__LINE__) { P.new(**{"x" => 1, y: 2}) }
t(__LINE__) { P.new({k => 1, y: 2}) }
t(__LINE__) { P.new({N.new => 1, y: 2}) }
t(__LINE__) { P.new(**{N.new => 1, y: 2}) }
t(__LINE__) { P.new(**{1 => 1, y: 2}) }
t(__LINE__) { P.new({1 => 1, y: 2}) }
t(__LINE__) { P[**h] }
t(__LINE__) { P.new(**{x: 1, y: 2}) }
t(__LINE__) { P.new(x: 1, y: 2) }
t(__LINE__) { P.new(x: 1) }
t(__LINE__) { P.new(x: 1, y: 2, z: 3) }
t(__LINE__) { P.new(1, 2) }
t(__LINE__) { P.new(k => 1) }
t(__LINE__) { P.new("x" => 1) }
t(__LINE__) { P.new(nil) }
t(__LINE__) { P.new({}) }
t(__LINE__) { P.new(**{}) }
t(__LINE__) { P.new(1, y: 2) }
t(__LINE__) { P.new([1, 2]) }
t(__LINE__) { P.new(Object.new) }
t(__LINE__) { P.members }
t(__LINE__) { S.new(**h) }
t(__LINE__) { S.new(h) }
t(__LINE__) { S.new({"x" => 1, "y" => 2}) }
t(__LINE__) { S.new("x" => 1, "y" => 2) }
t(__LINE__) { S.new(**{"x" => 1, y: 2}) }
t(__LINE__) { S.new({k => 1, y: 2}) }
t(__LINE__) { S.new({N.new => 1}) }
t(__LINE__) { S.new(**{N.new => 1}) }
t(__LINE__) { S.new(**{1 => 1}) }
t(__LINE__) { S.new(x: 1, z: 3) }
t(__LINE__) { S.new(1, 2) }
t(__LINE__) { S.new(nil) }
t(__LINE__) { S.new(k => 1) }
t(__LINE__) { S.new("x" => 1) }
t(__LINE__) { S2.new(**h) }
t(__LINE__) { S2.new(h) }
t(__LINE__) { S2.new("x" => 1) }
t(__LINE__) { S2.new(x: 1, y: 2) }
t(__LINE__) { S2.new(**{"x" => 1}) }
S3 = Struct.new(:x, :y, keyword_init: false)
t(__LINE__) { S3.new(x: 1, y: 2) }
t(__LINE__) { S3.new(**h) }
S4 = Struct.new(:x, :y) 
t(__LINE__) { S4.new(x: 1, y: 2) }
t(__LINE__) { S4.new({x: 1, y: 2}) }
t(__LINE__) { S4.new(**{x: 1, y: 2}) }
def kw(**o) = o
t(__LINE__) { kw(**h) }
t(__LINE__) { kw(**{N.new => 1}) }
t(__LINE__) { kw(**{"s" => 1}) }
t(__LINE__) { kw(**{1 => 2}) }
def kw2(x:, **o) = [x, o]
t(__LINE__) { kw2(**{x: 1, "s" => 2}) }
t(__LINE__) { kw2(**{k => 1, x: 2}) }
class Cv; def to_str = ($n += 1; "x"); end
$n = 0
t(__LINE__) { P.new(**{Cv.new => 1, y: 2}) }
t(__LINE__) { $n }
$n = 0
h2 = {Cv.new => 1, y: 2}
t(__LINE__) { P.new(**h2) }
t(__LINE__) { $n }
$n = 0
t(__LINE__) { P.new(Cv.new => 1, y: 2) }
t(__LINE__) { $n }
$n = 0
t(__LINE__) { P.new(**{Cv.new => 1}) }
t(__LINE__) { $n }
class Kn; def initialize(s) = @s = s; def to_str = @s; end
t(__LINE__) { P.new(**{Kn.new("x") => 1, y: 2, Kn.new("z") => 0}) }
t(__LINE__) { P.new(**{Kn.new("x") => 1, y: 2, "z" => 0, w: 1}) }
