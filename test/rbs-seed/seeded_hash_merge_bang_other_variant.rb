# merge! and update of a Hash a signature pins (Hash[Symbol, SmbB]) with a
# Hash of another variant, or a box that holds one (a Hash of mixed keys the
# program builds): the call compiled to a NoMethodError, "undefined method
# 'merge!' for an instance of Hash". Each pair is stored as recv[k] = v
# stores it.
# spinel: rbs-seed-run
class SmbB
  def initialize(n) = @n = n
  attr_reader :n
end
class SmbD
  attr_reader :methods, :counts
  def initialize
    @methods = {}
    @counts = {}
  end
end
def smb_mixed(k, v)
  n = {}
  n[k] = v
  n
end
def smb_any(x) = x
d = SmbD.new
sym = ARGV.empty? ? :a : "a"
d.methods.merge!(smb_mixed(sym, SmbB.new(1)))
p d.methods.size, d.methods[:a].n
d.methods.update(smb_mixed(:b, SmbB.new(2)))
p d.methods.keys
r = d.methods.merge!(smb_any({ c: SmbB.new(3) }))
p r.equal?(d.methods), d.methods.keys
d.methods.merge!(smb_mixed(:a, SmbB.new(9)))
p d.methods[:a].n, d.methods.size
d.counts.merge!(smb_mixed("x", 1))
d.counts.merge!(smb_any({ "y" => 2 }))
p d.counts
m = d.methods.merge(smb_mixed("s", 5))
p m.size, d.methods.size
d.methods.merge!(smb_mixed(:m1, SmbB.new(4)), smb_mixed(:m2, SmbB.new(5)))
p d.methods.keys
begin
  d.methods.merge!(smb_any(5))
rescue TypeError => e
  puts e.message
end
begin
  d.methods.merge!(smb_any(nil))
rescue TypeError => e
  puts e.message
end
d.methods.freeze
begin
  d.methods.merge!(smb_mixed(:q, SmbB.new(1)))
rescue FrozenError => e
  puts e.class
end
