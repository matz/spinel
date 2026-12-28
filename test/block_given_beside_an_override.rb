# A class with its own block_given? changes what its instances answer, and
# nothing for the calls that never run on them.
class K
  def block_given? = :custom
  def ask = (block_given? ? :yes : :no)
  def raw = block_given?
end
class L < K; end
class M
  def ask = (block_given? ? :yes : :no)
  def dflt(x = block_given?) = x
end
class N
  undef_method :block_given?
  def ask = (block_given? ? :yes : :no)
end
def probe
  block_given? ? :yes : :no
end
def dflt(x = block_given?) = x
p probe
p probe { }
p dflt
p K.new.ask, K.new.raw, L.new.raw
p M.new.ask, M.new.ask { }, M.new.dflt
begin
  p N.new.ask
rescue NoMethodError => e
  p e.name
end
p K.new.instance_eval { block_given? }

# self&. in a block whose self is any value: the call is typed for every block_given? of the program
class Bare < BasicObject
  def block_given? = :custom
end
Bare.new
p [:nil_self, nil.instance_eval { self&.block_given? }]
p [:int_self, 1.instance_eval { self&.block_given? }]
def held(x) = x.instance_eval { self&.block_given? ? :yes : :no }
p [held(1), held(nil), held("s")]
p [held(1) { }, held(nil) { }]
