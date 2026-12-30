# A signal named by an object is its #to_str; a value of another class is no signal, by its class name.
class S; def to_str = "USR1"; end
class N; end
class Bad; def to_str = 3; end
trap("USR1") { puts "got" }
def t; p yield; rescue TypeError, ArgumentError, SignalException => e; puts "#{e.class}: #{e.message}"; end
t { Process.kill(S.new, Process.pid) }
sleep 0.05
t { Process.kill(N.new, Process.pid) }
t { Process.kill(Bad.new, Process.pid) }
[S.new, "USR1", :USR1, "SIGUSR1", nil, 1.5, N.new].each { |v| t { Process.kill(v, Process.pid) }; sleep 0.05 }
t { trap(S.new) { puts "got2" } .class }
t { Process.kill(:USR1, Process.pid) }
sleep 0.05
t { Signal.trap(N.new) { } }
t { SignalException.new(S.new).message }
t { SignalException.new(N.new).message }
class Int; def to_int = 15; end
class NilStr; def to_str = nil; end
t { SignalException.new(Int.new).message }
t { SignalException.new(15.7).message }
t { SignalException.new(Int.new, "m").message }
t { Process.kill(NilStr.new, 0) }
t { trap(Int.new) { } }
class V; def initialize(s) = @s = s; def to_str = @s; end
old = trap(V.new("USR2")) { puts "u2" }
p old
Process.kill(V.new("SIGUSR2"), $$)
sleep 0.05
class Mb; def to_str = +"USR" << "2"; end
x = [Mb.new, 3][ARGV.size]
Process.kill(x, $$)
sleep 0.05
begin; trap(N.new){}; rescue => e; p e; end
begin; trap(nil){}; rescue => e; p e; end
begin; trap(1.5){}; rescue => e; p e; end
begin; SignalException.new(nil); rescue => e; p e; end
begin; SignalException.new(1.5); rescue => e; p e; end
begin; Process.kill("FOO",0); rescue => e; p e; end
begin; Process.kill([],0); rescue => e; p e; end
