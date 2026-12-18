# A blockless max_by / sort_by / group_by on a boxed collection, in a send
# by a run-time name or written out, is an Enumerator over its items; on a
# value that is no collection it is the call's NoMethodError.
def fwd(o, meth, *args, &block) = o.send(meth, *args, &block)
x = [{ a: 1, b: 3 }, 1][0]
name = "max" + "_by"
p fwd(x, name.to_sym).class
e = fwd(x, ("sort" + "_by").to_sym)
p e.each { |k, v| -v }
p fwd([3, 1, 2], ("min" + "_by").to_sym).class
p fwd([3, 1, 2], ("group" + "_by").to_sym).each { |v| v.odd? }
begin
  fwd("abc", name.to_sym)
rescue NoMethodError => ex
  p ex.message
end
y = [[3, 1, 2], 1][0]
p y.max_by.class
p y.sort_by.each { |v| -v }
p y.partition.each { |v| v > 1 }
