# A boxed Thread's name=, priority= and report_on_exception=: a receiver
# that runs code runs before an argument whose boxed values_at hoists its index.

t = Thread.new { 5 }
t.join(5)
$order = []
def thr_pick(a, i)
  $order << :recv
  a[i]
end
box = [1, t]
nv = [["o"], 7]
pv = [[2], 7]
rv = [[true], 7]
thr_pick(box, 1).name = nv[0].values_at(($order << :arg; 0))[0]
(($order << :recv); box[1]).priority = pv[0].values_at(($order << :arg; 0))[0]
box[($order << :recv; 1)].report_on_exception = rv[0].values_at(($order << :arg; 0))[0]
p $order
$order = []
p((($order << :recv); box[1]).name = nv[0].values_at(($order << :arg; 0))[0])
p box[($order << :recv; 1)].public_send(:priority=, pv[0].values_at(($order << :arg; 0))[0])
p $order
p [t.name, t.priority, t.report_on_exception]
