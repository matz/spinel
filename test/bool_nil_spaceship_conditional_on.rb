# one that runs compiles; this one answers as the builtin does
class Object
  def <=>(o) = self == o ? 0 : nil
end if ARGV.empty?
p true <=> true
p nil <=> nil
p true <=> false
xs = [true, false, nil]
i = ARGV.size
p xs[i] <=> xs[i]
p xs[i] <=> xs[i + 1]
p true.send(:<=>, true)
p nil.send(:<=>, false)
