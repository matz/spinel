require_relative "strcoerce"
class Texty
  def to_str = "text"
  def to_s = "other"
end
class Label
  def to_str = nil
  def to_s = "label"
end
class Wrong
  def to_str = 123
end
s = +"abc"
p StrCoerce.implicit(s).equal?(s), StrCoerce.convert(s).equal?(s)
[Texty.new, Label.new, Wrong.new, nil, 5, :a, [1]].each do |v|
  begin
    p StrCoerce.convert(v)
  rescue TypeError => e
    p e.message
  end
  begin
    p StrCoerce.implicit(v)
  rescue TypeError => e
    p e.message
  end
end
class NoText
  def to_s = nil
end
begin
  p StrCoerce.convert(NoText.new)
rescue TypeError => e
  p e.message
end
class Bare < BasicObject
  def to_str = "bare"
end
class Ghost
  def method_missing(name, *args) = name == :to_str ? "ghost" : super
  def respond_to_missing?(name, all = false) = name == :to_str || super
end
class Sly
  def method_missing(name, *args) = name == :to_str ? "sly" : super
end
class Hidden
  private
  def to_str = "hidden"
end
class Silent < BasicObject
end
[Bare.new, Ghost.new, Sly.new, Hidden.new].each do |v|
  p StrCoerce.convert(v), StrCoerce.implicit(v)
end
[Silent.new].each do |v|
  %i[convert implicit].each do |name|
    StrCoerce.public_send(name, v)
  rescue TypeError => e
    p e.message
  end
end
# a respond_to? or respond_to_missing? of the class's own
class Denies
  def to_str = "denies"
  def respond_to?(name, all = false) = name == :to_str ? false : super
end
class Answers
  def respond_to?(name, all = false) = name == :to_str || super
  def method_missing(name, *args) = name == :to_str ? "answers" : super
end
class DeniesMissing
  def respond_to?(name, all = false) = name == :to_str ? false : super
  def method_missing(name, *args) = name == :to_str ? "denies" : super
end
class OneArgument
  def to_str = "one"
  def respond_to?(name) = false
end
class OneArgumentYes
  def to_str = "one yes"
  def respond_to?(name) = true
  def respond_to_missing?(name, all = false) = super
end
class AsksAll
  def respond_to?(name, all = false) = all
  private
  def to_str = "asks all"
end
class NoneMissing
  def respond_to_missing?(name, all = false) = false
  def method_missing(name, *args) = name == :to_str ? "none" : super
end
class Defined
  def to_str = "defined"
  def respond_to_missing?(name, all = false) = false
end
class BareDenies < BasicObject
  def to_str = "bare"
  def respond_to?(name, all = false) = false
end
class BareMissing < BasicObject
  def method_missing(name, *args) = name == :to_str ? "bare missing" : super
end
[Denies, Answers, DeniesMissing, OneArgument, OneArgumentYes, AsksAll, NoneMissing, Defined, BareDenies, BareMissing].each do |klass|
  value = klass.new
  begin
    p StrCoerce.implicit(value)
  rescue TypeError => e
    p e.message
  end
end
class RaisingMissing
  def to_str = "exists"
  def respond_to_missing?(name, all = false) = raise("asked")
end
p StrCoerce.implicit(RaisingMissing.new)
# a NoMethodError of the method's own goes on, and a BasicObject's respond_to?
# may take one argument
class SuperS < BasicObject
  def to_s = super
end
class SuperStr < BasicObject
  def to_str = super
end
class SuperObj
  def to_str = super
end
class OneYes < BasicObject
  def to_str = "one yes"
  def respond_to?(name) = true
end
class OneNo < BasicObject
  def to_str = "one no"
  def respond_to?(name) = false
end
class OneS < BasicObject
  def to_s = "one s"
  def respond_to?(name) = name == :to_s
end
[SuperS, SuperStr, SuperObj, OneYes, OneNo, OneS].each do |klass|
  %i[convert implicit].each do |name|
    begin
      p StrCoerce.public_send(name, klass.new)
    rescue NoMethodError => e
      p e.class, e.name
    rescue TypeError => e
      p e.message
    end
  end
end
# the same from a method of one object's own
class Bare729 < BasicObject; end
s2 = Bare729.new
def s2.to_str = super
s3 = Bare729.new
class << s3
  private def to_str = super
end
[s2, s3].each do |v|
  %i[convert implicit].each do |name|
    begin
      p StrCoerce.public_send(name, v)
    rescue NoMethodError => e
      p e.class, e.name
    rescue TypeError
      p TypeError
    end
  end
end
# the hook's arity is read before it is called: an ArgumentError of its own goes
# on, a private hook on a BasicObject counts, and a respond_to? is asked once
class Raises
  def to_str = "raises"
  def respond_to?(name, all = false)
    return super unless name == :to_str
    raise ArgumentError, "wrong number of arguments (given 2, expected 1)"
  end
end
class BarePrivateNo < BasicObject
  def to_str = "private no"
  private def respond_to?(name, all = false) = false
end
class Once
  def to_str = "once"
  def respond_to?(name, all = false)
    return super unless name == :to_str
    @asked = (@asked || 0) + 1
    @asked == 1
  end
  def respond_to_missing?(name, all = false) = false
end
class Absent
  def respond_to?(name, all = false) = name == :to_str || super
  def respond_to_missing?(name, all = false) = false
  def method_missing(name, *args) = name == :to_str ? "absent" : super
end
class Present
  def respond_to?(name, all = false) = name == :to_str || super
  def respond_to_missing?(name, all = false) = name == :to_str || super
  def method_missing(name, *args) = name == :to_str ? "present" : super
end
[Raises, BarePrivateNo, Once, Absent, Present].each do |klass|
  begin
    p StrCoerce.implicit(klass.new)
  rescue TypeError => e
    p e.message
  rescue ArgumentError => e
    p e.message
  end
end
# a singleton's to_str where the class's respond_to_missing? says no
lone = NoneMissing.new
def lone.to_str = "lone"
p StrCoerce.implicit(lone)
