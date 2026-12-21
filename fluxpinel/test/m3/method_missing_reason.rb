# The reason that the builtin method_missing reads for a super is the one of the last miss, as in CRuby: an inner
# call that missed, and a hook that returned or raised, leave their reason in place
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message.sub(/#<Class:0x\h+>/, "C")}"
end

class Inner1; def method_missing(n, *a) = n == :bar ? 1 : super; end
class Inner2; def method_missing(n, *a) = n == :bar ? (begin; zork; rescue NameError; end; 1) : super; end
class Inner3; def method_missing(n, *a) = n == :bar ? (begin; raise "x"; rescue; end; 1) : super; end
class Inner4; def method_missing(n, *a) = n == :bar ? raise("boom") : super; end
class Inner5; end

[Inner1, Inner2, Inner3, Inner4, Inner5].each do |ic|
  mm = Class.new do
    define_method(:method_missing) do |n, *a|
      if n == :foo
        begin
          ic.new.bar
        rescue RuntimeError, NoMethodError
        end
        super(n, *a)
      else
        super(n, *a)
      end
    end
  end
  t { mm.new.instance_eval { foo } }
  t { mm.new.foo }
  t { mm.new.instance_eval { foo() } }
end

class Plain
  def method_missing(n, *a) = super
end
t { Plain.new.instance_eval { zork } }
t { Plain.new.zork }
t { Plain.new.instance_eval { zork() } }

# a miss inside a fiber leaves the reason of the outer fiber alone
class Outer
  def initialize(&b) = @b = b
  def method_missing(n, *a)
    @b.call
    super
  end
end
zo = Object.new
t { Outer.new { Fiber.new { begin; zo.zz; rescue NoMethodError; end }.resume }.instance_eval { foo } }
t { Outer.new { Fiber.new { begin; zo.zz; rescue NoMethodError; end }.resume }.foo }
t do
  f = Fiber.new { begin; zo.zz; rescue NoMethodError; end; Fiber.yield 1; 2 }
  Outer.new { f.resume }.instance_eval { foo }
end

# a new fiber takes the reason of the one that made it, a Thread does not
class Spawn
  def initialize(&b) = @b = b
  def method_missing(n, *a) = @b.call(-> { super(n, *a) })
  private def pv = 1
end
t { Spawn.new { |s| Fiber.new { s.call }.resume }.instance_eval { foo } }
t { Spawn.new { |s| Fiber.new { s.call }.resume }.pv }
t { Spawn.new { |s| Enumerator.new { |y| s.call }.next }.instance_eval { foo } }
t do
  Spawn.new do |s|
    f = Fiber.new { s.call }
    begin; zo.zz; rescue NoMethodError; end
    f.resume
  end.instance_eval { foo }
end
t do
  Spawn.new do |s|
    th = Thread.new { s.call }
    th.report_on_exception = false
    th.value
  end.instance_eval { foo }
end

# a super that finds no method is a miss too, and leaves its reason
class NoSup; def go = super; end
def miss = (begin; NoSup.new.go; rescue NoMethodError; end)
class AfterSuper
  def method_missing(n, *a)
    miss
    super
  end
end
t { AfterSuper.new.instance_eval { foo } }
t { AfterSuper.new.foo }
t { AfterSuper.new.foo(1, 2) }
p((AfterSuper.new.foo(1) rescue [$!.name, $!.args]))

# the last of nested misses wins
class Nested
  def method_missing(n, *a)
    miss
    begin; Object.new.instance_eval { zz }; rescue NameError; end if n == :bare
    super
  end
end
t { Nested.new.instance_eval { bare } }
t { Nested.new.other }
class Outer2
  def method_missing(n, *a)
    begin; Nested.new.instance_eval { bare }; rescue NameError; end
    miss
    super
  end
end
t { Outer2.new.instance_eval { foo } }

# inside respond_to_missing?
class Asked
  def respond_to_missing?(n, i = false)
    miss
    false
  end
  def method_missing(n, *a)
    respond_to?(:nope)
    super
  end
end
t { Asked.new.instance_eval { foo } }

# a super miss in a fiber made in method_missing stays in that fiber
class InFiber
  def method_missing(n, *a)
    Fiber.new { miss }.resume
    super
  end
end
t { InFiber.new.instance_eval { foo } }
t { InFiber.new.foo }
class FromFiber
  def method_missing(n, *a) = Fiber.new { miss; super(n, *a) }.resume
end
t { FromFiber.new.instance_eval { foo } }
class SuperInFiber
  def method_missing(n, *a)
    miss
    Fiber.new { super(n, *a) }.resume
  end
end
t { SuperInFiber.new.instance_eval { foo } }
