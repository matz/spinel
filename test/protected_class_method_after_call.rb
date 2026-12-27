# A later `protected` or `private` on a class method, the class's own or
# an inherited one: a call before the word answers, one after it is
# refused where self is no class at or below the word's; a later public
# word takes it back.
Row = Struct.new(:a)
class << Row
  def saved(x) = x
end
def call_it = (Row.saved(1) rescue :err)
p call_it
class << Row
  protected :saved
  def run = saved(4)
  def run2 = Row.saved(5)
end
p call_it
p Row.run, Row.run2

class P
  def self.mk = :mk
end
class C < P
  def self.via = (C.mk rescue :err)
end
def runc = (C.mk rescue :err)
p runc, C.via
class << C
  protected :mk
end
p runc, C.via
class << C
  public :mk
end
p runc, C.via
class << C
  private :mk
end
p runc, C.via

class P2
  def self.mk = :mk2
end
class C2 < P2; end
def run2 = (C2.mk rescue :err)
p run2
class C2
  private_class_method :mk
end
p run2
class C2
  public_class_method :mk
end
p run2
