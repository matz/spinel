# A subclass's protected def closes the method to a caller of the superclass from where it runs: until then the call
# reaches the superclass's own, which is open to that caller.
class S
  protected def three = 3
  def peek(o) = o.three
  def peek_in(o) = [1].map { o.three }
  def told(o) = (o.three rescue $!.message)
end
class T < S; end
class U < T; end
class V < S
  def three = 7
end
def go
  [S, T, U, V].each do |a|
    [S, T, U, V].each do |b|
      p [a, b, (a.new.peek(b.new) rescue $!.message), (a.new.peek_in(b.new) rescue $!.message)]
    end
  end
  p S.new.told(T.new)
end
go
class T
  def three = 33
  protected :three
end
go

# a receiver of one class
class A
  protected def four = 4
  def peek(o) = o.four
end
class B < A; end
def ask(a) = p((a.peek(B.new) rescue $!.message))
ask(A.new)
ask(B.new)
class B
  protected def four = 44
end
ask(A.new)
ask(B.new)
