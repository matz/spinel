# A class's own class_eval, module_exec or instance_eval that calls super runs,
# and its super is the class's method Module or Object has, or a superclass's own.
class K
  def self.class_eval(*a, &b)
    ($log ||= []) << [:ce, a.size]
    super
  end
end
K.class_eval { def foo = 7 }
K.class_eval do
  def bar = 8
  private def baz = 9
end
p K.new.foo, K.new.bar, (K.new.baz rescue $!.message), $log
begin
  K.class_eval(1, 2) { 3 }
rescue ArgumentError => e
  p e.message
end
p K.class_eval { self }
class S < K; end
S.class_eval { def only_s = 1 }
p S.new.only_s, (K.new.only_s rescue :none), $log.size
class M2
  def self.module_exec(x, &b)
    $x = x
    super(x + 1, &b)
  end
end
p M2.module_exec(1) { |v| [self, v] }, $x
class E
  class << self
    def class_eval(&b)
      $seen = true
      r = super
      [:got, r]
    end
  end
end
p E.class_eval { name }, $seen

class A
  @n = :a
  def self.instance_eval(&b)
    $l = [:a, *$l]
    super
  end
end
class B < A
  @n = :b
  def self.instance_eval(&b)
    $l = [:b, *$l]
    super
  end
end
p B.instance_eval { @n }, $l
p A.instance_eval { @n }, $l
