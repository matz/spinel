class String
  def pm(a) = yield(a)
end
class T
  def initialize = @s = +"ts"
  def to_str = @s
  def s = @s
end
class U
  def to_str = +"fresh"
end
t = T.new
r = "a".pm(t) { |v| String(v) }
r << "5"
p t.s, r
r = "a".pm(U.new) { |v| String(v) }
r << "6"
p r
r = "a".pm(nil) { |v| v }
