class NilClass
  protected def prot = :prot
end
class K; def prot = :k; end
def pick(f) = f ? K.new : nil
x = pick(ARGV.size > 5)
p((x.prot rescue :nme))
y = nil
p((y.prot rescue :nme))
