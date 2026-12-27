# A function of Kernel bound to an object with a method of its name
def t(l) = puts("#{l}: #{(begin; yield; rescue StandardError, ScriptError => e; "#{e.class} #{e.message[/\A[^
]*/][0, 100].gsub(/0x\h+/, "")}"; end).inspect}")
class RK; def puts(*) = :own; def format(*) = :own; def require(*) = :own; def raise(*) = :own; def rand(*) = :own; def Integer(*) = :own; def load(*) = :own; def require_relative(*) = :own; def p(*) = :own; def lambda(*) = :own; def loop(*) = :own; def catch(*) = :own; def sleep(*) = :own; def exit(*) = :own; def print(*) = :own; end
t(13) { o = RK.new; k = ->(m, *a, &bl) { Kernel.instance_method(m).bind_call(o, *a, &bl) }; [k.(:format, "%02d", 3), k.(:Integer, "4"), k.(:rand, 1), k.(:puts, "x"), k.(:print, "y\n"), k.(:require, "set"), k.(:p, 5), (k.(:raise, "z") rescue $!.message), k.(:sleep, 0).class, (k.(:catch, :q) { throw :q, 7 })] rescue [$!.class, $!.message] }
t(14) { begin; Kernel.instance_method(:exit).bind_call(RK.new, 3); rescue SystemExit => e; e.status; end }
t(15) { Kernel.instance_method(:load).bind_call(RK.new, "/nope.rb") }
p Kernel.send(:sleep, 0).class rescue p $!.message
p Kernel.public_send(:sleep, 0).class rescue p $!.message
p Kernel.method(:sleep).call(0).class rescue p $!.message
p Kernel.instance_method(:sleep).bind_call(3, 0).class rescue p $!.message
