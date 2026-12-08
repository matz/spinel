# A method a later statement defines is absent, from a method list and from
# a call, until that statement runs.
class Thing; def early = 1; end
p Thing.instance_methods(false)
begin; Thing.new.late; puts "called"; rescue NoMethodError; puts "NoMethodError"; end
class Thing; def late = 2; end
p Thing.instance_methods(false).sort
p Thing.new.late

# the other lists, and a list inside a method
class Box; def a = 1; end
class SubBox < Box; end
module Mix; def mix_a = 1; end
class Inc; include Mix; end
def lists(o)
  [Box.instance_methods(false).sort, Box.public_instance_methods(false).sort, Box.instance_methods.include?(:b),
   Box.public_instance_methods.include?(:b), SubBox.instance_methods.include?(:b), o.methods.include?(:b),
   o.public_methods(false).sort, o.public_methods.include?(:b), o.respond_to?(:b), Box.method_defined?(:b),
   Mix.instance_methods(false).sort, Inc.instance_methods.include?(:mix_b), Inc.new.methods.include?(:mix_b)]
end
def try(o, m)
  o.send(m)
rescue NoMethodError
  :nme
end
bx = Box.new
p lists(bx)
p try(bx, :b), try(SubBox.new, :b), try(Inc.new, :mix_b), (bx.b rescue :nme)
p(Box.instance_methods(false).include?(:b) ? bx.b : :guarded)
class Box; def b = 2; end
module Mix; def mix_b = 2; end
p lists(bx)
p try(bx, :b), try(SubBox.new, :b), try(Inc.new, :mix_b), bx.b
p(Box.instance_methods(false).include?(:b) ? bx.b : :guarded)

# a later class_eval block
p Box.instance_methods(false).include?(:c), try(bx, :c)
Box.class_eval { def c = 3 }
p Box.instance_methods(false).include?(:c), try(bx, :c)

# a list of singleton methods beside them
p bx.singleton_methods, bx.methods(false), try(bx, :d)
class Box; def d = 4; end
p try(bx, :d)
