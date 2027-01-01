module Parent
  class Reader
    def ask
      x = 3
      [binding.local_variable_get(:x), Module.nesting, __dir__ == File.dirname(__FILE__)]
    end
    def using(x) = x
    def load(x) = x
    def binding_name = :own
    def own = [using(1), load(2), binding_name]
  end
end
obj = Parent::Reader.new
2.times do
  p obj.ask, obj.own
  p obj.instance_eval("1 + 2")
  p obj.send(:instance_eval, "2 + 3")
  p Parent.module_eval("Reader").name
  p Parent::Reader.class_eval("1 + 5")
  p Kernel.eval("1 + 6")
end
class Args
  def pick(a, b, c) = [a, b, c]
  def value=(v)
    :ignored
  end
  def forward(...) = pick(...)
end
def collect(value)
  GC.start
  value
end
2.times do
  p Args.new.pick(+"a", collect(+"b"), collect(+"c"))
  p Args.new.forward(*[1, 2], k: 3)
  p (Args.new.value = 42)
  p nil&.pick(raise, raise, raise)
end
