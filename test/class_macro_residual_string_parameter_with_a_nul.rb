# The String parameter holds a NUL byte, which the compile-time run's text
# ends at: a local holds the String the macro is given, whole.
class Registry
  def self.cols = (@cols ||= [])
  def self.add(c) = cols << c
end
class Comment
  def self.record(col, as)
    Registry.add(col)
    define_method(as) { col }
  end
  record "a\0#{1}b", :ab
end
c = Registry.cols[0]
p Comment.new.ab, c.frozen?, Comment.new.ab.equal?(c), c.encoding, c.bytes, c.valid_encoding?, c.size
Comment.new.ab << "Z" unless c.frozen?
p c
