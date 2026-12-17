# A boxed String's bang method reads the receiver after the argument's
# to_str has changed it.
class Affix
  def initialize(r) = @r = r
  def to_str
    @r << "!"
    "!"
  end
end
s = +"old"
t = [s, 1][0]
p t.delete_suffix!(Affix.new(s))
p s
class Pre
  def initialize(r) = @r = r
  def to_str
    @r.replace("apple")
    "a"
  end
end
s = +"old"
t = [s, 1][0]
p t.delete_prefix!(Pre.new(s))
p s
s = +"old"
{ k: s }[:k].delete_suffix!(Affix.new(s))
p s
s = +"old"
t = [s, 1][0]
class Other
  def initialize(r) = @r = r
  def to_str
    @r << "!"
    "x"
  end
end
p t.delete_suffix!(Other.new(s))
p s
p [s, 1][0].strip!
p [+" a ", 1][0].strip!
