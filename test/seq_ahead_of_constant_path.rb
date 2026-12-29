# A sequence ahead of ::, or as a superclass, runs before the constant is read.
$log = []
class Outer
  class In
    LIST = [1, 2]
    def self.make(*a) = a
  end
  def go = ($log << :g; Outer)::In::LIST.map { |x| x + 1 }
end
p Outer.new.go, $log
p (($log << :a; Outer)::In)::LIST, $log
p Outer::In.make(1, ($log << :b; Outer)::In.make(2)), $log
x = nil
p x&.foo(($log << :no; Outer)::In), $log
p (true || ($log << :no; Outer)::In), $log
k = ($log << :k; Outer)::In
p k, k.make(3), $log
def pick(o) = o
p pick(($log << :c; Outer)::In).make, $log
h = { ($log << :h; Outer)::In => 1 }
p h, $log
begin
  ($log << :m; Outer)::Nope.new
rescue NameError => e
  p e.message, $log
end
p [3, 4].map { |v| ($log << v; Outer)::In.make(v) }, $log
$log = []
class D
  def self.inherited(k) = $log << k.name
  def hi = :hi
end
module M; class F; def go = :go; end; end
class Y < ($log << :y; D)
  $log << :body
end
p Y.new.hi, $log
class X < ($log << :x; M)::F
  def go = [super, 1]
end
p X.new.go, X.superclass, $log
module N
  class W < ($log << :w; Object)::D; end
  p W.new.hi, $log.last(2)
end
if $log.size > 1
  class V < ($log << :v; D); end
end
p V.new.hi, $log.last(2)
$log = []
class Err < ArgumentError; end
case 1
when ($log << :w; Object)::Integer then p $log
end
begin
  raise Err, "x"
rescue ($log << :r; Object)::Err => e
  p e.message, $log
end
p D.new.is_a?(($log << :i; Object)::D), $log
($log << :n; Object)::D.new
p $log
