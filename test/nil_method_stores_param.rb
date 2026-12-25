# A NilClass method that changes its argument, called on a variable that is
# nil and otherwise holds a value of another type: the caller's object changes.
class Thing; end

def helper(a) = a.push(2.5)

class NilClass
  def push_two(a) = a.push("s", 2)
  def tail(s) = s << "!"
  def drop(a) = a.clear

  def take(a:)
    a << "e"
    a.size
  end

  def index(a)
    helper(a)
  end

  def fetch(a, b = 2)
    a.default = :q
    a.size + b
  end
end

def int(i) = i > 0 ? 1 : nil
def text(i) = i > 0 ? "t" : nil
def list(i) = i > 0 ? [7] : nil
def thing(i) = i > 0 ? Thing.new : nil

b = [1]
text(0).push_two(b)
p b
s = +"ab"
int(0).tail(s)
p s
d = [1, 2]
int(0).drop(d)
p d
x = [1, 0]
p list(0).take(a: x)
p x
z = [1, 0]
thing(0).index(z)
p z
h = { "s" => 1 }
p text(0).fetch(h)
p h
