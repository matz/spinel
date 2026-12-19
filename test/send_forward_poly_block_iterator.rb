# A send by a run-time name that forwards its block, on a boxed receiver:
# the builtin block iterators (max_by, sort_by, group_by, ...) answer
# through it as they do written out.
def fwd(o, meth, *args, &block) = o.send(meth, *args, &block)

class F
  def fwd(o, meth, *args, &block) = o.send(meth, *args, &block)
end

h = [{ a: 1, b: 3, c: 2 }, 1][0]
a = [[3, 1, 2], "x"][0]
by = "_by"
p fwd(h, ("max" + by).to_sym) { |k, v| v }
p fwd(h, ("min" + by).to_sym) { |k, v| v }
p fwd(a, ("sort" + by).to_sym) { |v| -v }
p fwd(a, ("group" + by).to_sym) { |v| v.odd? }
p F.new.fwd(a, ("max" + by).to_sym) { |v| -v }
p F.new.fwd(h, ("partition").to_sym) { |k, v| v > 1 }
begin
  fwd("abc", ("max" + by).to_sym) { |c| c }
rescue NoMethodError => e
  p e.message
end
