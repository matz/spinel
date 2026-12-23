# A Range literal whose begin is written as nil answers nil to #begin when
# the value is stored or returned, as an omitted begin does: `x =
# (nil..5).begin` raised TypeError converting the nil to an Integer.

x = (nil..5).begin
p x
p x.nil?

y = (nil..nil).begin
p y

def f = (nil..nil).begin
p f

def g = (nil...3).begin
p g

v = ((nil)..5).begin
p v

# the other bound, and a literal with both ends, keep their Integer
p((nil..5).end)
z = (nil..5).end
p z + 1
w = (1..5).begin
p w + 1
e = (1..nil).end
p e
