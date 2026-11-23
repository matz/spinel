# A String an ivar, a global, a class variable or a constant holds, written
# into an Array literal (spliced or not) that a block then changes through the
# element: the element is the slot's own String.
H = +"c"
$g = +"g"
class Box
  @@k = +"k"
  def initialize; @i = +"i"; end
  def run
    r = instance_exec(*[@i]) { |t| t << "1"; t }
    p [@i, r.equal?(@i)]
    r = instance_exec(1, *[$g]) { |n, t| t << "2"; t }
    p [$g, r.equal?($g)]
    r = instance_exec(*[@@k, 1]) { |t, n| t << "3"; t }
    p [@@k, r.equal?(@@k)]
    r = instance_exec([H]) { |a| a[0] << "4"; a[0] }
    p [H, r.equal?(H)]
    r = [*[@i]].each { |t| t << "5" }[0]
    p [@i, r.equal?(@i)]
    r = [*[$g]].map { |t| t << "6"; t }[0]
    p [$g, r.equal?($g)]
    r = yield_it(*[@@k]) { |t| t << "7"; t }
    p [@@k, r.equal?(@@k)]
    r = [@i, nil].each { |t| t << "8" if t }[0]
    p [@i, r.equal?(@i)]
  end
  def yield_it(*a) = yield(*a)
end
Box.new.run
f = "frozen"
begin
  [*[f]].each { |t| t << "!" }
rescue FrozenError => e
  p e.class
end
$n = nil
begin
  instance_exec(*[$n]) { |t| t << "!" }
rescue NoMethodError => e
  p e.class
end
