# A visibility word that repeats what the class inherits makes no entry of its own, so a later change of the
# superclass's method reaches the class. A word that differs makes one, which no later change above it moves.

def t = (yield rescue "#{$!.class}: #{$!.message}")

class Top
  def again = 14
  def redone = 16
  def kept = 18
  private :again, :redone, :kept

  def self.cagain = 24
  def self.credone = 26
  private_class_method :cagain, :credone
end
class Repeats < Top
  private :again, :redone
  public :kept
  private_class_method :cagain, :credone
end
def again(o) = o.again
def redone(o) = o.redone
def kept(o) = o.kept
def cagain(k) = k.cagain
def credone(k) = k.credone

p t { again(Repeats.new) }, t { redone(Repeats.new) }, t { kept(Repeats.new) }, t { kept(Top.new) }
p t { cagain(Repeats) }, t { credone(Repeats) }

class Top
  public :again
  def redone = 17
  def kept = 19
  private :kept
  public_class_method :cagain
  def self.credone = 27
end

p t { again(Repeats.new) }, t { redone(Repeats.new) }, t { kept(Repeats.new) }, t { kept(Top.new) }
p t { cagain(Repeats) }, t { credone(Repeats) }

# the same where nothing calls the methods before the superclass changes them
class Base
  def later = 34
  def again_later = 36
  private :later, :again_later
end
class Same < Base
  private :later, :again_later
end
class Base
  public :later
  def again_later = 37
end
def later(o) = o.later
def again_later(o) = o.again_later
p t { later(Same.new) }, t { again_later(Same.new) }, t { later(Base.new) }, t { again_later(Base.new) }

# a word of a builtin class over a word on Object: it differs from Object's, whatever the builtin's own table says
class Object
  private :methods
end
class Integer
  public :methods
end
p 1.methods.class, t { "s".methods }

# a no-op class-method word does not hide a private method inherited via extend
module ExtPrivate
  private def secret = 41
end
class ExtBase
  extend ExtPrivate
  private_class_method :secret
end
class ExtSub < ExtBase; end
p t { ExtBase.secret }, t { ExtSub.secret }, ExtBase.send(:secret), ExtSub.send(:secret)
