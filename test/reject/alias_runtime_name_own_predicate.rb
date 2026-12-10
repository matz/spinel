# spinel: reject-unsupported: unsupported call
# ... where alias_method by names the run gives is beside the program's own method_defined? and private_method_defined?.
class C
  def f = 1
  def self.method_defined?(*) = false
  def self.private_method_defined?(*) = false
  def self.keep(m) = alias_method(m, m)
end
p C.keep([:f, :x][ARGV.size])
