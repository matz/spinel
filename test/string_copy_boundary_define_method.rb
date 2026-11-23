# A String handed to a method define_method defines, and to one it forwards to.
class K
  define_method(:app) { |s| s << "!" ; s }
  define_method(:two) { |s, t = (+"t")| s << "1"; t << "2"; [s, t] }
end
$g = +"g"
k = K.new
r = k.app($g)
p [$g, r.equal?($g)]
@i = +"i"
p k.two(@i, $g)
p [@i, $g]
[+"z"].each { |x| k.app(x); p x }
