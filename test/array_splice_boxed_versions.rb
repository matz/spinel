def splice(x)
  a = [0, :end]
  a[0, 1] = x
  p a
end

x = ARGV.empty? ? "abc" : 42
splice(x)

class String
  def to_ary = [1]
end
splice(x)

class String
  def to_ary = [2]
end
splice(x)

class String
  def swap
    def to_ary = [3]
  end
end
"".swap
splice(x)
