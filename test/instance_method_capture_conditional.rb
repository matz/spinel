# Capture the definition that ran, including its body and arity.
class A
  def m = :parent
end
class B < A
  def m = :old
end

k = ARGV.empty? ? B : A
p k.instance_method(:m).owner
saved = k.instance_method(:m)
class B
  if ARGV.empty?
    def m(x) = [:new, yield(x)]
  end
end
p k.instance_method(:m).owner
active = k.instance_method(:m)
p saved.arity, active.arity
p saved.bind_call(B.new)
p active.inspect.include?("B#m(x)")
p active.super_method.owner, active.super_method.bind_call(B.new)
p active.bind_call(B.new, 7) { |x| x + 1 }

class B
  def n = :kept
end
p k.instance_method(:n).owner
class B
  unless ARGV.empty?
    def n = :skipped
  end
end
p k.instance_method(:n).owner
p k.instance_method(:n).bind_call(B.new)

# Without an earlier local def the selector can still be nil.
class C < A
end
k2 = ARGV.empty? ? C : A
lookup = -> { k2.instance_method(:m) }
p lookup.call.owner
class C
  if ARGV.empty?
    def m = __callee__
  elsif ARGV.size > 1
    def m = :second
  end
end
p lookup.call.bind_call(C.new)
