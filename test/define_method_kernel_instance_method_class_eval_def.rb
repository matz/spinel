# A def of a Kernel method's name in class_eval or module_eval text is the
# class's own method, and a define_method from Kernel.instance_method of
# another name in the same program still runs Kernel's.
class C
  class_eval "def class; 123; end"
  define_method(:same, Kernel.instance_method(:itself))
  define_method(:cold, Kernel.instance_method(:frozen?))
end

class E
  module_eval <<~RUBY
    def is_a?(k); :text; end
    def p(*a); :text; end
    def format(*a); :text; end
    def instance_variable_get(n); :text; end
    def instance_variable_set(n, v); :text; end
  RUBY
  define_method(:me, Kernel.instance_method(:itself))
end

c = C.new
p c.class
p c.same.equal?(c)
p c.cold
e = E.new
p e.is_a?(E)
p e.p(1)
p e.format("%d", 1)
p e.instance_variable_set(:@v, 4)
p e.instance_variable_get(:@v)
p e.me.equal?(e)
