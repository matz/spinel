# `self.class::T` and `self::T` with T bound nowhere raise NameError naming
# the class the lookup ran on, not the one the method is defined in
class ScmPipe
  def t = self.class::T
  def self.st = self::T
end
class ScmNamed < ScmPipe; end
module ScmMod
  def self.t = self::T
end

def scm_try
  yield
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

# a name bound by a multiple assignment, read by const_get, or held by a
# builtin ancestor is found as before; a class-level inspect is not called
class ScmMulti
  SCM_A, SCM_B = 42, 43
  def self.a = self::SCM_A
end
p ScmMulti.a
class ScmGet
  def self.path = self::String
  def self.get = const_get(:String)
end
p ScmGet.get
module ScmMath
  include Math
  def self.pi = self::PI
end
p ScmMath.pi.round(2)
class ScmInspect
  def self.inspect = raise("inspect called")
  def self.t = self::SCM_NONE
end
begin
  ScmInspect.t
rescue NameError => e
  p [e.class, e.name]
end
