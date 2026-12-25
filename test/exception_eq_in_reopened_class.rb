# A == a reopened builtin exception class defines answers for it and for the
# classes below it, the nearest one up the ancestry first.
class StandardError
  def ==(o) = o == :std
end
class RuntimeError
  def ==(o) = o == 1
end
class ArgumentError
  def tag = 1
end
class Sub < ArgumentError
end
class Own < ArgumentError
  def ==(o) = o == :own
end
[ArgumentError, Sub, Own, RuntimeError, NotImplementedError].each do |k|
  begin
    raise k, "a"
  rescue Exception => x
    p [k, x == :std, x == :own, x != :std, x == x]
  end
end
e = ArgumentError.new("a")
p e == :std, e != :std, e == 1, [e].include?(:std)
begin
  Integer("z")
rescue => x
  p x == 1, x == :std
end
begin
  raise "r"
rescue => x
  p x == 1, x != 1, x == :std
end
