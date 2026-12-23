# `self.class::T` and `self::T` look T up on the class: a constant the
# program binds only at the top level is not reached through a class or
# module path, so the read raises NameError, as `Pipe::T` does
SCT_T = 5
SCT_S = "str"
Object::SCT_O = 4
class SctPipe
  def t = self.class::SCT_T
  def self.s = self::SCT_T
  def lex = SCT_T
end
class SctNamed < SctPipe; end
module SctMod
  def self.m = self::SCT_T
end
module SctOwn
  SCT_U = 7
end
class SctWithOwn
  include SctOwn
  def u = self.class::SCT_U
end
class SctStr
  def s = self.class::SCT_S
end
module SctOuter
  class SctIn
    def o = self.class::SCT_O
  end
end
class SctErr < StandardError
  def t = self.class::SCT_T
end

def sct_try
  p yield
rescue NameError => e
  p [e.message.sub(/0x\h+/, "XX"), e.name]
end
sct_try { SctPipe.new.t }
sct_try { SctNamed.new.t }
sct_try { SctPipe.s }
sct_try { SctMod.m }
sct_try { Class.new(SctPipe).new.t }
sct_try { SctPipe.new.lex }
sct_try { Object::SCT_T }
sct_try { SctWithOwn.new.u }
sct_try { SctStr.new.s }
sct_try { SctOuter::SctIn.new.o }
sct_try { SctErr.new.t }

# const_get does reach the top level, also where a subclass reads the path
class SctGet
  def self.get = const_get(:SCT_T)
end
class SctGetSub < SctGet
  def t = self.class::SCT_T
end
sct_try { SctGet.get }
sct_try { SctGetSub.get }
sct_try { SctGetSub.new.t }

# a constant written through Object names the receiver too
::Object::SCT_R = 6
class SctRooted
  def o = self.class::SCT_O
  def r = self.class::SCT_R
end
class SctRootedSub < SctRooted; end
sct_try { SctRootedSub.new.o }
sct_try { SctRootedSub.new.r }
sct_try { Class.new(SctRooted).new.o }
