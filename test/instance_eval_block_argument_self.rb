# The `&expr` of a self-rebinding call inside an instance_eval block is
# evaluated with the instance_eval's receiver as self, like the call's
# other arguments; only a literal block runs on a self of its own.
class Outer
  def to_proc = proc { |*| :outer }
  def pick = proc { |*| :outer_pick }

  def go = { a: 1 }.instance_eval { instance_exec(:a, &to_proc) }
  def go_self = { b: 2 }.instance_eval { instance_exec(:b, &self.to_proc) }
  def go_nested = { c: 3 }.instance_eval { instance_eval { instance_exec(:c, &to_proc) } }
  def go_literal = { d: 4 }.instance_eval { instance_exec(:d) { |k| self[k] } }
  def go_two
    { e: 5 }.instance_eval { [instance_exec(:e, &to_proc), instance_exec(:e, &to_proc)] }
  end
end

class Target
  def initialize(v) = @v = v
  def pick = proc { |*| @v }
end

class Other
  def run(t) = t.instance_eval { instance_exec(&pick) }
end

o = Outer.new
p o.go, o.go_self, o.go_nested, o.go_literal, o.go_two
p Other.new.run(Target.new(:target))
