# a block parameter that an intermediate method assigns a Proc to is that
# Proc where it is forwarded to a builtin, beside a class whose
# method_missing calls its block
class MmBlock
  def method_missing(n, *a, &b) = b ? [n, b.call] : [n, :noblock]
  def respond_to_missing?(*) = true
end
def outer(o, &b)
  b = proc { :kept }
  inner(o, &b)
end
def inner(o, &b)
  o.first(&b)
end
def plain(o, &b)
  inner(o, &b)
end
x = [MmBlock.new, [1, 2]][ARGV.size]
p outer(x)
p plain(x)
p plain(x) { :given }
