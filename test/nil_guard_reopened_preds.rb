# Reopened NilClass#is_a? and Integer#is_a? must not cause unsound nil narrowing.

class NilClass
  def is_a?(k)
    true
  end
end

def guarded_str(x)
  return :none unless x.is_a?(String)
  x.nil? ? :was_nil : x.upcase
end

p guarded_str("hi")
p guarded_str(nil)

$int_isa_cb = nil
class Integer
  def is_a?(k)
    $int_isa_cb.call if $int_isa_cb
    k == Integer
  end
end

def captured_int_isa
  x = 10
  $int_isa_cb = -> { x = nil }
  r = if x.is_a?(Integer)
        x.nil? ? :clobbered : x + 1
      else
        :no
      end
  $int_isa_cb = nil
  r
end

p captured_int_isa

class TrueClass
  def !
    true
  end
end

def guarded_not_nil(x)
  return :none unless !x.nil?
  x.nil? ? :was_nil : x.upcase
end

p guarded_not_nil("hi")
p guarded_not_nil(nil)
