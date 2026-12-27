# A NilClass method of a builtin's name that fills the Array its keyword is given.
class NilClass
  def index(a:)
    a.fill("s")
  end
end
def pk(f) = f ? [7] : nil
x = [1, 0]
p pk(false).index(a: x)
p x
