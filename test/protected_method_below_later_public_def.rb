# A protected method called from its class's own methods, on an instance of a subclass that is reopened with a
# public def of the name later: the calls before it reach the protected method, which is open to them.
class S
  protected def three = 3
  def peek(o) = o.three
end
class T < S; end
class Q; def ask(o) = o.three; end
def go(a) = p((S.new.peek(a) rescue $!.message), (T.new.peek(a) rescue $!.message), (Q.new.ask(a) rescue $!.message))
go(S.new)
go(T.new)
class T
  def three = 33
  public :three
end
go(S.new)
go(T.new)
p T.new.three
