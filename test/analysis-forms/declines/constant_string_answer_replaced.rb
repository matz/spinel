# A String constant's `to_s` answers the object itself: the call made on
# that answer replaces what the constant holds before the macro runs, so the
# guard's constant stays a name and the program is refused.
S = "la" + "bel"
S.to_s.replace("skip")
class C
  def self.f(n)
    attr_accessor(n) unless S.include?(n.to_s)
  end
  f :skip
  f :label
end
p C.instance_methods(false).sort
