# `self.class::T` and `self::T` with T found nowhere raise NameError naming
# the class the lookup ran on, not the one the method is defined in, by the
# builtin display (a class's own inspect is not called)
class ScmPipe
  def t = self.class::T
  def self.st = self::T
end
class ScmNamed < ScmPipe; end
module ScmMod
  def self.t = self::T
end

def scm_try
  p yield
rescue NameError => e
  p [e.message.sub(/0x\h+/, "XX"), e.name]
end
scm_try { ScmPipe.new.t }
scm_try { ScmNamed.new.t }
scm_try { ScmNamed.st }
scm_try { ScmMod.t }
scm_try { Class.new(ScmPipe).new.t }
k = Class.new(ScmNamed)
scm_try { k.st }
ScmLate = k
scm_try { k.new.t }

class ScmInspect
  def self.inspect = raise("inspect called")
  def self.t = self::SCM_NONE
end
class ScmInspectChild < ScmInspect; end
scm_try { ScmInspectChild.t }

# names the lookup does find are read as before
class ScmMulti
  SCM_A, SCM_B = 42, 43
  def self.a = self::SCM_A
end
scm_try { ScmMulti.a }
class ScmGet
  def self.path = self::String
  def self.get = const_get(:String)
end
scm_try { ScmGet.get }
module ScmMath
  include Math
  def self.pi = self::PI.round(2)
end
scm_try { ScmMath.pi }
module ScmIncM
  include Math
end
class ScmViaM
  include ScmIncM
  def self.pi = self::PI.round(2)
end
scm_try { ScmViaM.pi }
