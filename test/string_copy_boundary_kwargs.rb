# A String handed through keywords, a repeated keyword and a splatted Hash literal.
$g = +"g"
def kw(a:, b: +"x") = (a << "1"; b << "2")
kw(a: $g)
p $g
$h = +"h"
kw(a: $g, b: $h)
p [$g, $h]
kw(**{ a: $g })
p $g
l = ->(a:) { a << "!" }
l.call(a: $h)
p $h
