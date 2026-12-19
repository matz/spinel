# A send whose name the program joins from two literals reaches the
# Enumerable method it spells, written nowhere whole; a blockless one on a
# value that is no collection raises that method's NoMethodError.
def fwd(o, meth, *args, &block) = o.send(meth, *args, &block)
a = [[3, 1, 2], "x"][0]
by = "_by"
p fwd(a, ("group" + by).to_sym) { |v| v.odd? }
p fwd(a, ("group" + by).to_sym).class
y = ["abc", 1][0]
begin
  y.public_send(("group" + by).to_sym)
rescue NoMethodError => e
  p e.message
end
