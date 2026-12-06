# spinel: reject-unsupported: unsupported call
# ... where alias_method by names the run gives would call the program's method_added hook.
class Box
  def self.method_added(m) = puts("added #{m}")
  def self.keep(m) = alias_method(m, m)
  def size = 1
end
Box.keep(:size)
p Box.new.size
