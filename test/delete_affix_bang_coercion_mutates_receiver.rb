class Affix
  def initialize(receiver, replacement, affix)
    @receiver = receiver
    @replacement = replacement
    @affix = affix
  end

  def to_str
    @receiver.replace(@replacement)
    @affix
  end
end

s = +"old"
prefix = ["p", Affix.new(s, "apple" * 100, "a")].last
s.delete_prefix!(prefix)
p [s.size, s[0, 4]]

s = +"old"
suffix = ["e", Affix.new(s, "apple" * 100, "e")].last
s.delete_suffix!(suffix)
p [s.size, s[-4, 4]]
