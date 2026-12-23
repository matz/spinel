# A Struct base whose subclass defines the name.
def flags = "top"
public :flags
S = Struct.new(:a)
class T < S; def flags = [a]; end
#: (S) -> void
def go(x)
  p x.flags
end
go(T.new(1))
go(S.new(2))
