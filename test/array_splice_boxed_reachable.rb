class Writer
  def []=(i, v)
    v
  end
end
Writer.new[0] = 1

class String
  def to_ary = [1, 2]
end

x = ARGV.empty? ? 42 : "abc"
a = [0, :end]
a[0, 1] = x

class String
  def to_ary = [3]
end
p a
