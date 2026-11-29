# A class body's loop over an Array literal that sets constants unrolls
# (one const_set per entry) only where every name is a literal, or a literal
# written in pieces, once the block's variable is the entry's. Here the
# block computes the name (`n.sub`), so the loop stays as written, which
# Spinel refuses.
module M
  class Base; end
  %w[O_ne].each { |n| const_set(n.sub("_", ""), Class.new(Base)) }
end
p M::One.superclass
