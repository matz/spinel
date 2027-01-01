# Per-class and reopened-builtin instance_eval overrides split cleanly beside
# BasicObject#instance_eval: subclass overrides on a base-typed receiver, mixed
# boxed calls with block parameters, and break inside the block.
class Base
  def tag = :base

  def run
    instance_eval { |x| x == :sub_own ? x : tag }
  end
end

class Sub < Base
  def tag = :sub

  def instance_eval = yield(:sub_own)
end

def run_on(o)
  o.instance_eval { |x| x == :sub_own ? x : tag }
end

class Own
  def instance_eval
    yield(5)
    :after
  end
end

class OwnRet
  def instance_eval
    yield(5)
  end
end

class Plain
  def tag = :plain
end

class Integer
  def instance_eval
    yield(self + 100)
  end
end

b = ARGV.size == 0 ? Sub.new : Base.new
p [:run_on_base, run_on(Base.new)]
p [:run_on_sub, run_on(Sub.new)]
p [:run_on_b, run_on(b)]
p [:b_run, b.run]
p [Base.new, Sub.new].map(&:run)

p Own.new.instance_eval { |x| break x * 10 }
p [OwnRet.new, Plain.new].map { |o| o.instance_eval { |x| x.is_a?(Integer) ? x + 1 : x.tag } }
p [Own.new, Plain.new].map { |o| o.instance_eval { |x| break(x.is_a?(Integer) ? x * 10 : tag) } }

p 3.instance_eval { |x| x * 2 }
p "hi".instance_eval { upcase }
p [3, "hi", Plain.new].map { |o| o.instance_eval { |x| x.is_a?(Integer) ? x : x.is_a?(String) ? upcase : tag } }
