# A visibility word of a class body whose argument is a local holding a
# name, or a parenthesized sequence, applies to the name it evaluates to.
def try = yield rescue $!.message
class K
  def hi = 1
  name = :hi
  private name
end
p try { K.new.hi }
class L
  def hi = 1
  def ho = 2
  private (nil; :hi)
  n = "ho"
  protected n
end
p try { L.new.hi }
p try { L.new.ho }
class W
  private (nil; attr_writer :pw)
  def set = (self.pw = 5)
end
p W.new.respond_to?(:pw=, true)
p W.new.respond_to?(:pw=)
p W.new.set
$log = []
class V
  def a = 1
  private ($log << :ran; :a)
end
p $log
p try { V.new.a }
