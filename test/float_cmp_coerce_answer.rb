# Float#<=> and the other coerce-routed operators read a #coerce answer as
# CRuby's do_coerce does: an Array is the pair, nil declines, anything else
# is "coerce must return [x, y]".
class BadCoerce
  def coerce(other)
    :incorrect
  end
end
class NilCoerce
  def coerce(other)
    nil
  end
end
class PairCoerce
  def coerce(other)
    [other, 2.0]
  end
end
bad = BadCoerce.new
nc = NilCoerce.new
pc = PairCoerce.new
r001 = (4.2 <=> bad rescue $!.class.name + ": " + $!.message); p r001
r002 = (4.2 + bad rescue $!.class.name + ": " + $!.message); p r002
r003 = (4.2 < bad rescue $!.class.name + ": " + $!.message); p r003
r004 = (4.2 <=> nc); p r004
r005 = (4.2 + nc rescue $!.class.name + ": " + $!.message); p r005
r006 = (4.2 > nc rescue $!.class.name); p r006
r007 = (4.2 <=> pc); p r007
r008 = (4.2 + pc); p r008
r009 = (3 <=> bad rescue $!.class.name + ": " + $!.message); p r009
r010 = (3 - nc rescue $!.class.name + ": " + $!.message); p r010
