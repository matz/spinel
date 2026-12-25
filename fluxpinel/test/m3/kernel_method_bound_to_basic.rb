# A Kernel method bound to an object that lacks it, and Kernel in a class under BasicObject
def t(l) = puts("#{l}: #{(begin; yield; rescue NameError, ArgumentError, TypeError, RuntimeError, NotImplementedError => e; "#{e.class} #{e.message[/\A[^\n]*/][0, 100].gsub(/0x\h+/, "")}"; end).inspect}")
class P < BasicObject; def foo = 1; end
class U; undef_method :method; def foo = 2; end
class K < BasicObject; include ::Kernel; def foo = 3; end
class M; def method = :mine; def foo = 4; end
class S < BasicObject; def method_missing(n, *) = 9; def foo = 5; end
im = Kernel.instance_method(:method)
[P, U, M, S, K].each { |k| t("method #{k}") { im.bind(k.new).call(:foo).call }; t("bind_call #{k}") { im.bind_call(k.new, :foo).owner } }
%i[class is_a? singleton_class object_id respond_to? instance_variables inspect to_s hash frozen? send instance_variable_get public_send methods nil? then tap itself instance_of? kind_of? public_method extend define_singleton_method].each do |m|
  a = { is_a?: [BasicObject], kind_of?: [P], instance_of?: [P], respond_to?: [:foo], send: [:foo], public_send: [:foo], instance_variable_get: [:@a], public_method: [:foo], extend: [Comparable], define_singleton_method: [:zz, -> { 1 }] }[m] || []
  t("bound #{m}") { blk = %i[then tap].include?(m) ? proc { 1 } : nil; r = Kernel.instance_method(m).bind_call(P.new, *a, &blk); ::Kernel.instance_method(:class).bind_call(r).then { |c| c == ::Class ? [r == P, c] : c } }
  t("K #{m}") { blk = %i[then tap].include?(m) ? proc { 1 } : nil; r = K.new.__send__(m, *a, &blk); ::Kernel.instance_method(:class).bind_call(r).to_s[/\A[^:]*/] }
end
class K2 < BasicObject; include ::Kernel; def initialize = @a = 1; def go = [is_a?(::Kernel), respond_to?(:go), format("%d", 3), instance_variables, self.class.name]; def method_missing(n, *) = [:mm, n]; def respond_to_missing?(*) = true; end
t("K2") { K2.new.go }
t("K2 missing") { K2.new.zork }
t("K2 method") { K2.new.method(:zork).call }
t("K ==") { a = K.new; [a == a, a.equal?(a), a != a, a.eql?(a), K.new == a, a =~ 1] rescue $!.class }
t("P plain") { P.new.class }
t("P respond") { P.new.respond_to?(:foo) }
t("K puts") { K.new.puts(1) }
t("K defined") { class K; def d = [defined?(puts), defined?(is_a?), defined?(zork)]; end; K.new.d }
t("U normal") { U.new.method(:foo) }
t("bound frozen") { class Fz; def frozen? = :own; end; Kernel.instance_method(:frozen?).bind_call(Fz.new) }
t("Struct P") { Kernel.instance_method(:instance_variable_set).bind_call(P.new, :@q, 4) }
t("instance_methods") { K.instance_methods.include?(:is_a?) }
t("K ancestors") { K.ancestors.first(3) }
