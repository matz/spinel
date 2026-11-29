# spinel: reject-unsupported: unsupported call
# A top-level def that calls a private Kernel method with an argument bare,
# beside a class that defines its own method of the name, run on that
# class's instance, on another object and on main: refused as main's call
# is (Kernel's method has no route), not answered on the receivers.
def tq = yield rescue [$!.class, $!.message]
class K; def set_trace_func(x) = [:kst, x]; end
public def pv(x) = [set_trace_func(nil), x]
p tq { K.new.pv(1) }, tq { 4.pv(2) }, tq { pv(3) }
