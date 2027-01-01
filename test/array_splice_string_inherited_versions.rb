class S < String; end
def splice(x)
  a = [0, :end]
  a[0, 1] = x
  p a
end
x = ARGV.empty? ? S.new("abc") : 42
splice(x)
class String; def to_ary = [1]; end
splice(x)
class S; def to_ary = [2]; end
splice(x)
