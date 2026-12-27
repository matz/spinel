# A boxed receiver that holds a class answers the class method of a name a Proc or a Method has, also where a
# class no object is made of has an instance method of the name.
class K; def self.arity = 7; def self.unbind = 8; end
class O; def arity = 1; def unbind = 2; end
[K, :a].each { |k| p k.arity if k == K }
[K, :a].each { |k| p k.unbind if k == K }
class P
  def self.to_proc = ->(x) { x * 2 }
end
class R; def to_proc = ->(x) { x + 100 }; end
[P, :a].each { |k| p k.to_proc.is_a?(Proc) }
[P, :a].each { |k| p k.send(:to_proc).is_a?(Proc) }
[P, method(:puts), { a: 1 }, ->(x) { x }].each { |k| p k.to_proc.is_a?(Proc) }
begin; [P, 3].each { |k| k.to_proc }; rescue NoMethodError => e; puts e.message; end
class S
  class << self
    private def to_proc = ->(x) { x * 3 }
  end
end
[S, :succ].each { |k| p k.send(:to_proc).call(1) }
begin; [S, :succ].each { |k| k.to_proc }; rescue NoMethodError => e; puts e.message; end
