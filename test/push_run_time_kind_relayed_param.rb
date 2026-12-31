# A method pushes values whose kind is decided at run time into an Array that its caller got as a parameter and handed
# on, where another call passes nil: the Array the first caller built holds them.
def two = [9, :d]
def one(i) = [9, :d][i]

def splat(x) = x ? x.push(*two) : nil
def relay(x) = splat(x)
v = [1, 5]
relay(v)
p relay(nil), v

# through a safe navigation, and two methods
def safe(x) = x&.push(*two)
def safe1(x) = safe(x)
def safe2(x) = safe1(x)
w = ["s"]
safe2(w)
p safe2(nil), w

# one value
def value(x, i) = x ? x.push(one(i)) : nil
def relay_value(x, i) = value(x, i)
v = [1, 5]
relay_value(v, 1)
p relay_value(nil, 0), v

# one that fits
u = [1, 5]
relay_value(u, 0)
p u, u.sum

# a keyword
def kw(to:) = to ? to.push(*two) : nil
def relay_kw(to:) = kw(to: to)
k = [2.5]
relay_kw(to: k)
p relay_kw(to: nil), k

# an instance variable's Array, and unshift
class Holder
  def initialize = @list = [1, 5]
  def front(x) = x ? x.unshift(*two) : nil
  def relay(x) = front(x)
  def go
    relay(@list)
    relay(nil)
    @list
  end
end
p Holder.new.go
