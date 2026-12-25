# A program's own Thread.fork, defined by define_singleton_method or by a
# define_method that send calls on Thread.singleton_class, answers the call.
# Thread.start still makes a thread.
Thread.define_singleton_method(:fork) { |*a, &b| :own_fork }
p Thread.fork { 1 }
Thread.singleton_class.send(:define_method, :fork) { |*a, &b| "sent #{a.size}" }
p Thread.fork(1, 2) { 1 }
p Thread.start(4) { |x| x * 2 }.value
class Svc; define_singleton_method(:fork) { :svc }; end
p Svc.fork
