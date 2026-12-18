# A send by a name known only at run time that forwards its block to a
# Hash: the min_by / max_by arm with the block answers the pair.
class Bag
  def fwd(meth, *args, &block)
    store.send(meth, *args, &block)
  end

  def store = (@store ||= {a: 1, b: 3, c: 2})
end
o = Bag.new
name = "max" + "_by"
p o.fwd(name.to_sym) { |k, v| v }
p o.fwd(("min" + "_by").to_sym) { |k, v| v }
p o.fwd(name.to_sym).class
