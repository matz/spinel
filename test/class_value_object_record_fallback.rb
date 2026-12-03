# Dynamic TY_CLASS dispatch for members / keyword_init? when Object defines
# them alongside user class methods and Struct / Data classes.

class Object
  def members = "from_obj"
  def keyword_init? = :from_obj_kw
end

RecS = Struct.new(:x, keyword_init: true)
RecD = Data.define(:y)

class RecCustom
  def self.members = [:custom]
  def self.keyword_init? = :custom_kw
end

class RecPlain; end

[0, 1, 2, 3].each do |i|
  k = i == 0 ? RecS : (i == 1 ? RecCustom : (i == 2 ? RecPlain : RecD))
  p [i, k.members, k.keyword_init?]
end
