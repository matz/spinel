# Dynamic TY_CLASS shortcut for members / keyword_init? when no class defines
# a singleton override, but Object defines instance-level fallbacks.

class Object
  def members = [:from_obj]
  def keyword_init? = :from_obj_kw
end

ShortS = Struct.new(:x, keyword_init: true)
ShortD = Data.define(:y)
class ShortPlain; end

[0, 1, 2].each do |i|
  k = i == 0 ? ShortS : (i == 1 ? ShortPlain : ShortD)
  p [i, k.members, k.keyword_init?]
end

p [:plain_ie, ShortPlain.instance_eval { [members, self.members, keyword_init?, self.keyword_init?] }]
