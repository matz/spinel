# A String handed through a splat, a splatted Array literal and a rest parameter.
$g = +"g"
def app(a, b) = (a << "1"; b << "2")
def fwd(*r) = app(*r)
$h = +"h"
fwd($g, $h)
p [$g, $h]
arr = [$g, $h]
app(*arr)
p [$g, $h]
pr = ->(*r) { r.each { |x| x << "!" } }
pr.call($g, $h)
p [$g, $h]
