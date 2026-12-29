# Enumerator.product given a block that may be nil: with none it answers the product, with one it walks it and answers nil.
def prod(*a, &b) = Enumerator.product(*a, &b)
p prod([1, 2], [3]).to_a
p prod([1, 2], [3]).size
p(prod([1], [2, 3]) { |x| p x })

def pairs(&b) = Enumerator.product([1, 2], [3], &b)
e = pairs
p e.size
p(pairs { |x| p x })

class Token
  def product = "agent"
end
def ask(r, name, &b) = r.public_send(name, &b)
name = ["product", "size"][ARGV.size]
p ask(Token.new, name)
p ask([1, 2], name).size
p ask(Enumerator, name).to_a

def either(*a, &b) = b ? Enumerator.product(*a, &b) : Enumerator.product(*a)
p either([1], [2]).to_a
p(either([1], [2]) { |x| p x })

# (a block known to be none)
b = nil
q = Enumerator.product([1, 2], [3], &b)
p [q.class, q.to_a]
p Enumerator.product([1], [2], &nil).size
