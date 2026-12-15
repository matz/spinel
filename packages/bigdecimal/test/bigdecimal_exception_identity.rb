# The exception: keyword, the value and BigDecimal.mode's flag are true, false
# or nil by identity: an object whose == answers true is none of them, and
# one whose to_str gives "12.5" converts through it.
require "bigdecimal"

def show(label)
  r = yield
  puts "#{label}: #{r.class}: #{r.inspect}"
rescue => e
  puts "#{label}: #{e.class}"
end

class AlwaysEq
  def ==(_) = true
  def nil? = true
end

class StrEq
  def to_str = "12.5"
  def ==(_) = true
  def nil? = true
end

show("exc obj")          { BigDecimal("1", exception: AlwaysEq.new) }
show("exc obj bad")      { BigDecimal("abc", exception: AlwaysEq.new) }
show("to_str f")         { BigDecimal(StrEq.new, exception: false) }
show("to_str t")         { BigDecimal(StrEq.new, exception: true) }
show("to_str")           { BigDecimal(StrEq.new) }
show("to_str prec")      { BigDecimal(StrEq.new, 3) }
show("obj f")            { BigDecimal(AlwaysEq.new, exception: false) }
show("obj t")            { BigDecimal(AlwaysEq.new) }
show("mode flag obj")    { BigDecimal.mode(BigDecimal::EXCEPTION_NaN, AlwaysEq.new) }
show("nil")              { BigDecimal(nil) }
show("true f")           { BigDecimal(true, exception: false) }
