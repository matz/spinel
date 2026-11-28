# A program's own method named like a builtin that rebinds self
# (instance_exec, instance_eval) runs its block where the block stands; the
# builtin of that name, on a receiver whose class the program does not give
# its own, still runs the block on the receiver.

class Runner
  def instance_exec(*a) = yield(*a)
  def instance_eval = yield
end
class Sub < Runner; end
class Plain
  def tag = :plain
end
class Mk
  def self.instance_exec = yield
end
class Foo; end

runner = Runner.new
p "outer".instance_eval { runner.instance_exec { self } }
p "outer".instance_eval { runner.instance_eval { size } }
p "outer".instance_eval { runner.instance_exec { upcase } }
p "outer".instance_eval { [1].instance_exec { self } }
p "outer".instance_eval { Sub.new.instance_exec(1) { |v| [v, self] } }
p "outer".instance_eval { Plain.new.instance_exec { tag } }
p "outer".instance_eval { Mk.instance_exec { self } }
p "outer".instance_eval { String.instance_exec { self } }
p "outer".instance_eval { runner.instance_exec { "x".instance_eval { size } } }
p "outer".instance_eval { [runner.instance_exec { size }, [1, 2].instance_exec { size }] }
p "ab".instance_eval { "outer".instance_eval { runner.instance_exec { self } } }
p Foo.class_eval { [1].instance_exec { self } }
p Foo.class_eval { runner.instance_exec { self } }
