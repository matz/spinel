# spinel: int64
# BigDecimal(..., exception: false) and exception: true across valid and
# invalid values, precisions, to_str/to_int coercions, null bytes, and
# BigDecimal.mode exception flags.
require "bigdecimal"

def show(label)
  r = yield
  puts "#{label}: #{r.class}: #{r.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

class WithToStr
  def to_str = "12.5"
end

class WithBadToStr
  def to_str = "abc"
end

class WithNilToStr
  def to_str = nil
end

class WithNonStrToStr
  def to_str = 123
end

class WithNullToStr
  def to_str = "1\0"
end

class WithToInt
  def to_int = 5
end

class WithNegToInt
  def to_int = -1
end

class WithBadToInt
  def to_int = "5"
end

class WithToD
  def to_d = BigDecimal("7.5")
end

class PlainObj
end

class StrSub < String
end

# Valid inputs with exception: false
show("str valid")          { BigDecimal("12.5", exception: false) }
show("str ws underscore")  { BigDecimal("  -12_34.5e2  ", exception: false) }
show("str NaN")            { BigDecimal("NaN", exception: false) }
show("str Infinity")       { BigDecimal("Infinity", exception: false) }
show("str -Infinity")      { BigDecimal("-Infinity", exception: false) }
show("str sub valid")      { BigDecimal(StrSub.new("3.25"), exception: false) }
show("int")                { BigDecimal(42, exception: false) }
show("int prec")           { BigDecimal(42, 5, exception: false) }
show("int prec 17")        { BigDecimal(42, 17, exception: false) }
show("bignum")             { BigDecimal(10**30, exception: false) }
show("bd")                 { BigDecimal(BigDecimal("3.5"), exception: false) }
show("bd prec 17")         { BigDecimal(BigDecimal("3.5"), 17, exception: false) }
show("float")              { BigDecimal(1.5, exception: false) }
show("float prec 2")       { BigDecimal(1.5, 2, exception: false) }
show("float prec 0")       { BigDecimal(1.5, 0, exception: false) }
show("float prec 16")      { BigDecimal(1.5, 16, exception: false) }
show("float prec 1.9")     { BigDecimal(1.5, 1.9, exception: false) }
show("float prec -0.5")    { BigDecimal(1.5, -0.5, exception: false) }
show("float NaN")          { BigDecimal(Float::NAN, exception: false) }
show("float NaN prec 17")  { BigDecimal(Float::NAN, 17, exception: false) }
show("float Inf")          { BigDecimal(Float::INFINITY, exception: false) }
show("float Inf prec 17")  { BigDecimal(Float::INFINITY, 17, exception: false) }
show("float 0.0 prec 17")  { BigDecimal(0.0, 17, exception: false) }
show("rat prec 5")         { BigDecimal(Rational(1, 3), 5, exception: false) }
show("rat prec 0")         { BigDecimal(Rational(1, 3), 0, exception: false) }
show("to_str valid")       { BigDecimal(WithToStr.new, exception: false) }
show("to_str valid true")  { BigDecimal(WithToStr.new, exception: true) }
show("to_str prec 3")      { BigDecimal(WithToStr.new, 3, exception: false) }
show("to_int prec")        { BigDecimal(1.5, WithToInt.new, exception: false) }

# Invalid values returning nil with exception: false
show("str invalid")        { BigDecimal("abc", exception: false) }
show("str empty")          { BigDecimal("", exception: false) }
show("str spaces")         { BigDecimal("   ", exception: false) }
show("str bad underscore") { BigDecimal("1__2", exception: false) }
show("str trailing")       { BigDecimal("12.5x", exception: false) }
show("str sub invalid")    { BigDecimal(StrSub.new("nope"), exception: false) }
show("nil")                { BigDecimal(nil, exception: false) }
show("true")               { BigDecimal(true, exception: false) }
show("false")              { BigDecimal(false, exception: false) }
show("symbol")             { BigDecimal(:foo, exception: false) }
show("array")              { BigDecimal([], exception: false) }
show("plain obj")          { BigDecimal(PlainObj.new, exception: false) }
show("to_d obj")           { BigDecimal(WithToD.new, exception: false) }
show("to_str bad")         { BigDecimal(WithBadToStr.new, exception: false) }
show("to_str nil")         { BigDecimal(WithNilToStr.new, exception: false) }
show("to_int obj")         { BigDecimal(WithToInt.new, exception: false) }
show("rat no prec")        { BigDecimal(Rational(1, 3), exception: false) }
show("float prec 17")      { BigDecimal(1.5, 17, exception: false) }
show("float prec -1")      { BigDecimal(1.5, -1, exception: false) }
show("float prec -1.5")    { BigDecimal(1.5, -1.5, exception: false) }
show("str prec -1")        { BigDecimal("12.5", -1, exception: false) }
show("int prec -1")        { BigDecimal(42, -1, exception: false) }
show("bd prec -1")         { BigDecimal(BigDecimal("1"), -1, exception: false) }
show("rat prec -1")        { BigDecimal(Rational(1, 3), -1, exception: false) }
show("to_str prec -1")     { BigDecimal(WithToStr.new, -1, exception: false) }
show("prec neg to_int")    { BigDecimal(1.5, WithNegToInt.new, exception: false) }
show("bad str prec -1")    { BigDecimal("abc", -1, exception: false) }

# Errors that still raise with exception: false
show("to_str nonstr f")    { BigDecimal(WithNonStrToStr.new, exception: false) }
show("str prec str f")     { BigDecimal("12.5", "5", exception: false) }
show("str prec nil f")     { BigDecimal("12.5", nil, exception: false) }
show("nil prec str f")     { BigDecimal(nil, "x", exception: false) }
show("prec bad to_int f")  { BigDecimal(1.5, WithBadToInt.new, exception: false) }
show("null byte f")        { BigDecimal("1\0", exception: false) }
show("bad null byte f")    { BigDecimal("abc\0", exception: false) }
show("to_str null byte f") { BigDecimal(WithNullToStr.new, exception: false) }
show("3 args f")           { BigDecimal("1", 2, 3, exception: false) }

# exception: true errors and invalid exception: keyword values
show("str invalid true")   { BigDecimal("abc", exception: true) }
show("to_str bad true")    { BigDecimal(WithBadToStr.new, exception: true) }
show("to_str nil true")    { BigDecimal(WithNilToStr.new, exception: true) }
show("to_str nonstr true") { BigDecimal(WithNonStrToStr.new, exception: true) }
show("null byte true")     { BigDecimal("1\0", exception: true) }
show("str prec nil true")  { BigDecimal("12.5", nil, exception: true) }
show("exc nil")            { BigDecimal("abc", exception: nil) }
show("exc 1")              { BigDecimal("abc", exception: 1) }
show("exc sym")            { BigDecimal("abc", exception: :bad) }
show("exc 1 valid")        { BigDecimal("1", exception: 1) }
show("exc 1 nil bad prec") { BigDecimal(nil, "x", exception: 1) }
show("3 args bad exc")     { BigDecimal("1", 2, 3, exception: 1) }

# Runtime boolean exception: flag and method calls on nullable result
[true, false].each do |flag|
  show("dyn valid #{flag}") { BigDecimal("4.5", exception: flag) + 1 }
  show("dyn bad #{flag}")   { BigDecimal("nope", exception: flag) }
end

x = BigDecimal("12.5", exception: false)
y = BigDecimal("bad", exception: false)
puts "use: #{x&.to_s("F")}/#{y.nil?}/#{(y || BigDecimal(0)).to_s("F")}"

# BigDecimal.mode exception flags still raise FloatDomainError with exception: false
BigDecimal.save_exception_mode do
  BigDecimal.mode(BigDecimal::EXCEPTION_NaN, true)
  BigDecimal.mode(BigDecimal::EXCEPTION_INFINITY, true)
  show("mode NaN str f") { BigDecimal("NaN", exception: false) }
  show("mode Inf str f") { BigDecimal("Infinity", exception: false) }
  show("mode NaN flt f") { BigDecimal(Float::NAN, exception: false) }
  show("mode Inf flt f") { BigDecimal(Float::INFINITY, exception: false) }
  show("mode NaN bd f")  { BigDecimal(BigDecimal::NAN, exception: false) }
  show("mode NaN str t") { BigDecimal("NaN", exception: true) }
end
