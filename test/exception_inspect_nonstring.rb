class ENil < StandardError
  def inspect = nil
end

class EInt < StandardError
  def inspect = 123
end

class ESym < StandardError
  def inspect = :tag
end

class EEmpty < StandardError
  def inspect = ""
end

class ECustom < StandardError
  def inspect = "custom"
end

class ENul < StandardError
  def inspect = "a\0b"
end

class ESub < ENil
end

class EPlain < StandardError
end

module NilInspectMod
  def inspect = nil
end

class EMod < StandardError
  include NilInspectMod
end

class ESuper < StandardError
  def inspect = "wrap(#{super})"
end

class RangeError
  def inspect = nil
end

class ERangeSub < RangeError
  def inspect = "sub(#{super.inspect})"
end

def check_rescued(cls)
  begin
    raise cls, "m"
  rescue Exception => e
    p [cls.name, :direct, e.inspect, e.inspect.nil?]
    p [cls.name, :send, e.send(:inspect)]
    print "#{cls.name} p: "
    p e
    p [cls.name, :arr, [e].inspect]
    p [cls.name, :hash, { a: e }.inspect] unless cls == ENul
    p [cls.name, :bytes, e.inspect.bytes] if cls == ENul
    p [cls.name, :map, [e, "x"].map(&:inspect)]
    p [cls.name, :msg, e.to_s, e.message, e.detailed_message(highlight: false)]
  end
end

[ENil, EInt, ESym, EEmpty, ECustom, ENul, ESub, EPlain, EMod, ESuper,
 RangeError, FloatDomainError, ERangeSub, Exception].each { |cls| check_rescued(cls) }

en = ENil.new("m")
p [:typed_nil, en.inspect, [en].inspect]
print "typed_nil p: "
p en

ei = EInt.new("m")
p [:typed_int, ei.inspect, [ei].inspect]
print "typed_int p: "
p ei

p [:dollar_bang, $!.inspect]
print "dollar_bang p: "
p $!

# An #inspect that is not in force leaves the text of the class above.
class ERemoved < StandardError
  def inspect = 1
  remove_method :inspect
end

class ERemovedSub < EInt
  def inspect = :own
  remove_method :inspect
end

class EUndefined < StandardError
  def inspect = 1
  undef_method :inspect
end

class ENeverMade < StandardError
  def add = self.class.class_eval { def inspect = 7 }
end

module RemovedInspectMod
  def inspect = 1
  remove_method :inspect
end

class ERemovedMod < StandardError
  include RemovedInspectMod
end

class ERemovedText < StandardError
  def to_s = "own"
  def message = 5
  remove_method :to_s, :message
end

[ERemoved, ERemovedSub, EUndefined, ENeverMade, ERemovedMod, ERemovedText].each do |cls|
  begin
    raise cls, "m"
  rescue => e
    p [cls.name, (e.inspect rescue $!.class), ([e].inspect rescue $!.class), e.message]
  end
end

class ELater < StandardError
  def inspect = 3
end
begin
  raise ELater, "m"
rescue => e
  p e, e.inspect
  class ELater
    remove_method :inspect
  end
  p e, e.inspect
end
p ERemovedSub.new("t"), ERemoved.new("t")
