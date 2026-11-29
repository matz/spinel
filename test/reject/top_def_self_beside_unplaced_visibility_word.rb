# spinel: reject-unsupported: a call on another object of a top-level method that reads its self
# A visibility word in a method body may make pv private before the call:
# CRuby prints 1 here (hide never runs), and would raise the private
# method's error had it run. The call is refused, not answered with the
# undefined method's error, which CRuby never gives once the def has run.
class K; def initialize = @a = 1; end
def hide = private(:pv)
public def pv(x) = instance_variable_get(:@a)
p K.new.pv(1)
