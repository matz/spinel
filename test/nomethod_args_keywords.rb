# A NoMethodError's args holds a call's keyword arguments as CRuby's does:
# a trailing Hash after the positional ones.

class K
  def self.arm
    def method_missing(n, *a, **kw) = [:mm, n, a, kw]
  end
end
class J; end

b = K.new
p((b.baz(1, k: 2) rescue [$!.class, $!.args, $!.message]))
p((b.baz(k: +"s", j: [3]) rescue [$!.class, $!.args, $!.message]))
p((b.baz(1, "a" => 1, k: 2) rescue [$!.class, $!.args, $!.message]))
p((nil.baz(1, k: 2) rescue [$!.class, $!.args, $!.message]))
p((1.baz(k: 2) rescue [$!.class, $!.args, $!.message]))
x = [J.new, 1, "s", nil][ARGV.size % 4]
p((x.baz(1, k: 2) rescue [$!.class, $!.args, $!.message]))
def via(o) = (o.baz(1, k: [o.class]) rescue [$!.class, $!.args, $!.message])
p via(J.new)
def tp(*a, **kw) = a
p((Object.new.tp(1, k: 2) rescue [$!.class, $!.args, $!.message]))
K.arm
p b.baz(1, k: 2)
