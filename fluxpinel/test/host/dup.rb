# dup and clone of an object of the kernel (test/kernel/app.rb) by a
# script: a new object of the class with the same fields, after the
# initialize_copy of the kernel.

pr = FxKernel.record_pair
cp = pr.dup
p cp.equal?(pr), cp.class == pr.class
cp.right = "u"
p pr.right, cp.right, cp.left.equal?(pr.left)

b = FxKernel.basket
c = b.dup
c.add(3)
p b.items, c.items, b.copied, c.copied
d = b.clone
d.add(4)
p b.items, d.items, d.copied

# clone keeps the singleton methods, and dup does not
def b.tag = :tag
p b.clone.tag
begin
  b.dup.tag
rescue NoMethodError => e
  p e.class
end

# a Data stays frozen, and dup leaves an object that can change
pt = FxKernel.record_point
p pt.dup.frozen?, pt.clone.frozen?, pt.dup.x, pt.dup.equal?(pt)
p pr.dup.frozen?, pr.clone.frozen?, pr.clone(freeze: true).frozen?, pr.clone(freeze: false).frozen?
