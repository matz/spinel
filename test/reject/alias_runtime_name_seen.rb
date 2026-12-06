# spinel: reject-unsupported: unsupported call
# ... where alias_method by names the run gives may give a new name the program asks about.
class Box
  def self.copy(a, b) = alias_method(a, b)
  def size = 1
end
Box.copy(:length, :size)
p Box.new.respond_to?(:length)
