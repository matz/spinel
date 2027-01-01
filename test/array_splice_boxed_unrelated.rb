class Spare
  def to_ary = [1]
end
p Spare.new.class

x = ARGV.empty? ? [2, 3] : 42
a = [0, :end]
a[0, 1] = x

class Spare
  def to_ary = [4]
end
p a
