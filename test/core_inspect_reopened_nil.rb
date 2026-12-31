# Reopened inspects that answer nil, for the scalars and String.
class TrueClass; def inspect; end; end
class Symbol; def inspect; end; end
class String; def inspect; end; end
p true, :a, "s"
x = [true, 1][ARGV.size]
p x
y = [:a, 1][ARGV.size]
p y
z = ["a", 1][ARGV.size]
p z
p [true, :a, "s"]
class Integer
  def inspect
  end
end
p 3
x = [3, "a"][ARGV.size]
p x
p [3]
