# Program-defined Object#instance_eval and Object#instance_exec run for boxed
# user objects, builtin receivers, class values, implicit-self calls, and
# blocks that break, while a BasicObject subclass runs BasicObject's builtin.
class Object
  def instance_eval
    yield(1)
  end

  def instance_exec(v)
    yield(v + 1)
  end
end

class Base
  def run_eval
    instance_eval { |x| x * 10 }
  end

  def run_exec
    instance_exec(4) { |x| x * 10 }
  end
end

class Fwd
end

class Bare < BasicObject
  def tag = :bare
end

p [Base.new, Fwd.new].map { |o| o.instance_eval { |x| x * 10 } }
p [Base.new, Fwd.new].map { |o| o.instance_exec(4) { |x| x * 10 } }
p Base.new.run_eval
p Base.new.run_exec

p 3.instance_eval { |x| x * 10 }
p "s".instance_eval { |x| x * 10 }
p nil.instance_eval { |x| x * 10 }
p true.instance_eval { |x| x * 10 }
p false.instance_eval { |x| x * 10 }
p :a.instance_eval { |x| x * 10 }
p [1].instance_eval { |x| x * 10 }
p({ a: 1 }.instance_eval { |x| x * 10 })
p Base.instance_eval { |x| x * 10 }
p 3.instance_exec(4) { |x| x * 10 }
p "s".instance_exec(4) { |x| x * 10 }

p [Base.new, 3, "s", nil, true, :a, Base].map { |o| o.instance_eval { |x| x * 10 } }
p [Base.new, Bare.new].map { |o| o.instance_eval { |x| ::Integer === x ? x * 10 : tag } }

p 3.instance_eval { |x| break x * 20 }
p "s".instance_eval { |x| break x * 20 }
p Base.new.instance_eval { |x| break x * 20 }
p [Base.new, 3, "s"].map { |o| o.instance_eval { |x| break x * 20 } }
