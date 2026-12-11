# An Object method's ivar named as a Struct's member is kept beside the member.
class Object
  def store(v) = (@x = v)
end
S = Struct.new(:x)
s = S.new(1)
p s.store(2), s.x, s.instance_variable_get(:@x)
