# A Proc held in a local that instance_exec runs, and that is also called
# as it is or run on a second class, has the self of each run.
def name = :main
class Other
  def name = :other
end
pr = proc { name }
p pr.call
p Other.new.instance_exec(&pr)
class A; def name = :a; end
class B; def name = :b; end
pr2 = proc { name }
p A.new.instance_exec(&pr2), B.new.instance_exec(&pr2)
q = proc { |x| [name, x] }
p q.(1), A.new.instance_exec(2, &q), q[3]
l = lambda { name }
p [1].map { l.call }, B.new.instance_exec(&l)
# ...and passed as another call's block, or held in a Hash
class C; def name = :c; end
pr3 = proc { name }
p C.new.instance_exec(&pr3)
p [1].map(&pr3)
def run_it(&b) = b.call
p run_it(&pr3)
h = { k: pr3 }
p h[:k].call
pr4 = proc { name }
p A.new.instance_exec(&pr4), [2].map(&pr4)

# a Proc made from the local runs it later, on its own self
pr7 = proc { name }
p A.new.instance_exec(&pr7)
p pr7.curry.call
pr5 = proc { name }
p A.new.instance_exec(&pr5)
g = pr5 >> ->(x) { [x] }
p g.call
pr6 = proc { name }
p A.new.instance_exec(&pr6)
p pr6.dup.call, pr6.arity, pr6.lambda?
