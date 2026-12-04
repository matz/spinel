# Late instance-side definitions on multi-history names, including `super`
# reaching a superclass or module method defined later (#10866 ex. 3).

# 1. Motivating example #3: [1].each { P.class_eval { def g = "p" } } via super
class P; end
class C < P
  def g = "c+" + super
end

begin
  C.new.g
rescue NoMethodError => e
  p [:ex3_before, e.class, e.message]
end
[1].each { P.class_eval { def g = "p" } }
p [:ex3_after, C.new.g]

# 2. Super reached only through an alias (no direct CallNode of the method name)
class AliasBase; end
class AliasSub < AliasBase
  def step = "sub+" + super
  alias run_step step
end

p [:alias_before, (AliasSub.new.run_step rescue :none)]
AliasBase.class_eval { def step = "base" }
p [:alias_after, AliasSub.new.run_step]

# 3. Two-level superclass chain defined progressively
class GP; end
class Mid < GP; end
class Leaf < Mid
  def chain = "leaf+" + super
end

p [:chain_0, (Leaf.new.chain rescue :none)]
class GP
  def chain = "gp"
end
p [:chain_1, Leaf.new.chain]
class Mid
  def chain = "mid"
end
p [:chain_2, Leaf.new.chain]

# 4. Module included before its method is defined, reached via super
module LateMod; end
class ModUser
  include LateMod
  def mg = "u+" + super
end

def ask_mg(o)
  o.mg
rescue NoMethodError
  :none
end

mu = ModUser.new
p [:mod_before, ask_mg(mu)]
[1].each { LateMod.module_eval { def mg = "m" } }
p [:mod_after, ask_mg(mu)]

# 5. Forwarding super with arguments and explicit super with block
class ArgBase; end
class ArgSub < ArgBase
  def calc(x, y) = super + 100
  def with_blk(x) = super(x + 1) { |v| v * 2 }
end

p [:args_before, (ArgSub.new.calc(3, 4) rescue :none), (ArgSub.new.with_blk(5) rescue :none)]
[1].each do
  ArgBase.class_eval do
    def calc(x, y) = x * y
    def with_blk(x) = yield(x + 10)
  end
end
p [:args_after, ArgSub.new.calc(3, 4), ArgSub.new.with_blk(5)]

# 6. Two unrelated classes defining the same instance method name, one late, plus respond_to?
class UnrelA
  def tag = "a"
end
class UnrelB; end

ub = UnrelB.new
xs = [UnrelA.new, ub]
p [:unrel_before, ub.respond_to?(:tag), UnrelB.method_defined?(:tag), xs.map { |o| o.tag rescue :none }]
[1].each { UnrelB.class_eval { def tag = "b" } }
p [:unrel_after, ub.respond_to?(:tag), UnrelB.method_defined?(:tag), xs.map { |o| o.tag rescue :none }]
