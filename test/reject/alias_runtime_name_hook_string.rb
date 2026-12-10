# spinel: reject-unsupported: unsupported call
# ... where alias_method by names the run gives would call a method_added hook defined by a String name.
class Box
  define_singleton_method("method_added") { |m| puts "added #{m}" }
  def self.keep(m) = alias_method(m, m)
  def size = 1
end
Box.keep(:size)
p Box.new.size
