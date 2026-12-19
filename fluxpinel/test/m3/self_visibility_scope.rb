# self.private, self.public and self.protected set the default visibility of
# the scope they are in, a class body or a block with a scope of its own, and
# not of a class method's body. A Proc made in the class body sees the
# default as it is when the Proc runs.
class InMethod
  def self.build
    self.private
    def m; 1; end
    self.public
    def n; 1; end
  end
  build
end
p [InMethod.public_method_defined?(:m), InMethod.public_method_defined?(:n)]

class Captured
  self.private
  maker = proc { def m; 1; end }
  self.public
  maker.call
end
p [Captured.public_method_defined?(:m), Captured.private_method_defined?(:m)]

class Later
  self.private
  maker = proc { def m; 1; end }
  maker.call
  self.public
  def n; 2; end
end
p [Later.private_method_defined?(:m), Later.public_method_defined?(:n)]

class Inside
  self.private
  pr = proc { self.public; def q; 1; end }
  pr.call
  def r; 1; end
end
p [Inside.public_method_defined?(:q), Inside.public_method_defined?(:r)]

def make_class
  Class.new do
    self.private
    def m; 1; end
    self.public
    def n; 1; end
  end
end
k = make_class
p [k.private_method_defined?(:m), k.public_method_defined?(:n)]

# an eval with no binding starts with the caller's default, and a change in
# it ends with it; a class_eval of a String changes the default of the class
class EvalSelf; eval("self.private"); def after; 2; end; end
p EvalSelf.public_method_defined?(:after)
class EvalBare; eval("private"); def after; 2; end; end
p EvalBare.public_method_defined?(:after)
class EvalSees
  self.private
  eval("self.public; def inner; 1; end")
  def after; 2; end
end
p [EvalSees.public_method_defined?(:inner), EvalSees.private_method_defined?(:after)]
class ViaClassEval; end
ViaClassEval.class_eval("self.private; def inner; 1; end")
ViaClassEval.class_eval("def later; 1; end")
p [ViaClassEval.private_method_defined?(:inner), ViaClassEval.private_method_defined?(:later)]
