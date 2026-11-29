# spinel: not-cruby -- CRuby runs K's own format for the call on K below and Kernel's for the call on 3; Spinel keeps master's undefined method for both
# A top-level def that reads its self and calls a Kernel function bare
# (format), beside a class that defines its own format: CRuby calls the
# class's method on its instance. The def gets no version on another
# receiver, so a call on one raises the undefined method; main's own call
# runs Kernel's.
def tq = yield rescue [$!.class, $!.message]
class K; def format(*a) = :k; end
public def pv(x) = [format("%d", x), self.class]
p tq { K.new.pv(1) }, tq { 3.pv(2) }, tq { pv(3) }
p tq { [K.new, 4].map { |o| o.pv(5) } }
