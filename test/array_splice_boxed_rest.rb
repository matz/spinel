class Parts
  def to_ary(*args) = [1, args.length]
end

def insert(x)
  a = [0, :end]
  a[0, 1] = x
  p a
end

x = ARGV.empty? ? Parts.new : 42
insert(x)

class Parts
  def to_ary(*args) = [2, args.length]
end

insert(x)
