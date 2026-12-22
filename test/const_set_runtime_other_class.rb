# `k.const_set(:N, v)` with k known only at run time sets the one constant N
# only where k is the class that holds it: another class has no storage for an
# N of its own, and the call raises rather than change the holder's.
class CsrBase
  ITEMS = [0]
  def show = self.class::ITEMS.inspect
end
class CsrSub < CsrBase; end

def csr_set(k, v)
  k.const_set(:ITEMS, v)
rescue NotImplementedError
  :refused
end

p csr_set(CsrBase, [1])
p CsrBase::ITEMS
# CRuby sets CsrSub's own
r = csr_set(CsrSub, [2])
puts r == :refused || r == [2]
p CsrBase::ITEMS, CsrBase.new.show

def csr_make(v)
  k = Class.new(CsrBase)
  k.const_set(:ITEMS, v)
  k
rescue NotImplementedError
  nil
end
csr_make([3])
p CsrBase::ITEMS

CSR_TOP = 1
def csr_top(k) = k.const_set(:CSR_TOP, 2)
csr_top([Object, CsrBase][ARGV.size])
p CSR_TOP
begin
  csr_top([Object, CsrBase][ARGV.size + 1])
rescue NotImplementedError
end
p CSR_TOP

# the value is evaluated before either check, as CRuby evaluates the call's operands
$csr_n = 0
# (the value stored is a plain Integer: under promote the count may be a big one, which CSR_TOP cannot hold)
def csr_count(k) = k.const_set(:CSR_TOP, ($csr_n += 1; 7))
[CsrBase, nil].each do |k|
  csr_count(k)
rescue NotImplementedError, NoMethodError
end
p $csr_n
