# A to_h with a block on an Array or a Hash runs the builtin's to_h, so it does
# not stop a Struct's own to_h from reaching Struct#to_h through super.
S = Struct.new(:x) do
  def to_h
    super.merge(y: 2)
  end
end

p S.new(1).to_h
p [1, 2].to_h { |v| [v, v * 10] }
pairs = { a: 1 }
p pairs.to_h { |k, v| [v, k] }

# Asking whether the override exists, or sending its name with no block, is
# no way for a block to reach it.
W = Struct.new(:x) do
  def to_h
    super
  end
end

p W.new(1).to_h
p W.new(1).respond_to?(:to_h)
p W.new(1).send(:to_h)

# `...` forwarding with no block anywhere keeps the conversion.
G = Struct.new(:x) do
  def to_h
    super
  end
end

def plain_fwd(obj, ...) = obj.to_h(...)
p plain_fwd(G.new(1))

# Nor does a chain of `...` forwarding that no call gives a block at its entry.
K = Struct.new(:x) do
  def to_h
    super
  end
end

def chained_fwd(obj, ...) = obj.to_h(...)
def chain_entry(...) = chained_fwd(...)
p chain_entry(K.new(1))
