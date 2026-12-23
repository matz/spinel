# A deep call chain still is followed to its end: a class-body call whose
# 80th method defines may define. The macro after it waits for it, refused.
module Macros
  def attribute(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Base
  extend Macros
  def self.sfx = "a"
  def self.switch = step1
  def self.step1 = step2
  def self.step2 = step3
  def self.step3 = step4
  def self.step4 = step5
  def self.step5 = step6
  def self.step6 = step7
  def self.step7 = step8
  def self.step8 = step9
  def self.step9 = step10
  def self.step10 = step11
  def self.step11 = step12
  def self.step12 = step13
  def self.step13 = step14
  def self.step14 = step15
  def self.step15 = step16
  def self.step16 = step17
  def self.step17 = step18
  def self.step18 = step19
  def self.step19 = step20
  def self.step20 = step21
  def self.step21 = step22
  def self.step22 = step23
  def self.step23 = step24
  def self.step24 = step25
  def self.step25 = step26
  def self.step26 = step27
  def self.step27 = step28
  def self.step28 = step29
  def self.step29 = step30
  def self.step30 = step31
  def self.step31 = step32
  def self.step32 = step33
  def self.step33 = step34
  def self.step34 = step35
  def self.step35 = step36
  def self.step36 = step37
  def self.step37 = step38
  def self.step38 = step39
  def self.step39 = step40
  def self.step40 = step41
  def self.step41 = step42
  def self.step42 = step43
  def self.step43 = step44
  def self.step44 = step45
  def self.step45 = step46
  def self.step46 = step47
  def self.step47 = step48
  def self.step48 = step49
  def self.step49 = step50
  def self.step50 = step51
  def self.step51 = step52
  def self.step52 = step53
  def self.step53 = step54
  def self.step54 = step55
  def self.step55 = step56
  def self.step56 = step57
  def self.step57 = step58
  def self.step58 = step59
  def self.step59 = step60
  def self.step60 = step61
  def self.step61 = step62
  def self.step62 = step63
  def self.step63 = step64
  def self.step64 = step65
  def self.step65 = step66
  def self.step66 = step67
  def self.step67 = step68
  def self.step68 = step69
  def self.step69 = step70
  def self.step70 = step71
  def self.step71 = step72
  def self.step72 = step73
  def self.step73 = step74
  def self.step74 = step75
  def self.step75 = step76
  def self.step76 = step77
  def self.step77 = step78
  def self.step78 = step79
  def self.step79 = step80
  def self.step80
    define_singleton_method(:sfx) { "b" }
    nil
  end
  attribute :title
  switch
  attribute :body
end
p Base.instance_methods(false).sort
