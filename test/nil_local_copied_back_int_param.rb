# A local that only holds nil, copied out and back (`t = x; x = t`), is
# boxed: passed to a parameter another call gives an Integer, its nil is
# the parameter's, as a nil-only local's is.
def unread(k, v) = :y
p unread(0, 1)
x = nil
p unread(1, x)
t = x; x = t

def used(k, v) = v.inspect
p used(0, 1)
y = nil
p used(1, y)
t = y; y = t

def add(k, v) = k + v
p add(0, 1)
z = nil
begin
  p add(1, z)
rescue TypeError, NoMethodError => e
  p e.class
end
t = z; z = t
