# raise of a class that inherits a self.exception of the program's: the
# method's `new` builds the raised class (it built the defining class unless
# the program also wrote J.exception out), by a constant and by a class
# value; and with a copy made for the subclass, a raise of the defining class
# still has its own method (the C did not compile). raise of an object that
# is no exception calls its own #exception.
class K < StandardError
  def self.exception(*a)
    puts "exception called #{a.inspect}"
    new("custom")
  end
end
class J < K; end
begin; raise K; rescue => e; p e.message, e.class; end
begin; raise K, "m"; rescue => e; p e.message, e.class; end
begin; raise J, "sub"; rescue => e; p e.message, e.class; end
begin; raise J; rescue => e; p e.message, e.class; end
def r(c) = raise(c, "arg")
begin; r(K); rescue => e; p e.message, e.class; end
begin; r(J); rescue => e; p e.message, e.class; end
begin; r(ArgumentError); rescue => e; p e.message, e.class; end
k = [K, J][1]
begin; raise k; rescue => e; p e.class; end
class Obj; def exception(*a) = RuntimeError.new("from obj #{a.inspect}"); end
begin; raise Obj.new; rescue => e; p e.message; end
begin; raise Obj.new, "x"; rescue => e; p e.message; end
o = Obj.new
begin; raise o; rescue => e; p e.message; end
class NoExc; end
begin; raise NoExc.new; rescue TypeError => e; p e.message; end
