# A splatted File whose class's own to_a answers nil spreads the File itself in Ruby.
class File
  def to_a = nil
end
f = File.open("/dev/null")
p [*f].size
