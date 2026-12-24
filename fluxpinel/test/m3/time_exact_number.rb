# Time.at, Time#+ and Time#- with an object that converts to a number.
class Wrap
  def initialize(v) = @value = v
  def respond_to_missing?(m, _) = @value.respond_to?(m)
  def method_missing(...) = @value.public_send(...)
  def coerce(o) = [o, 1000]
end
class I; def to_int = 5; end
class R; def to_r = 5r; end
class Both; def to_r = 11/2r; def to_int = 7; end
class Bad; def to_r = "x"; def to_int = 7; end
class None; end
class Sub < Time; end

def t
  v = yield
  p v.is_a?(Time) ? v.getutc : v
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end

epoch = Time.at(0).utc
[Wrap.new(90), Wrap.new(1.5), Wrap.new(1/3r), Wrap.new(2**40), I.new, R.new, Both.new, Bad.new, None.new].each do |o|
  t { Time.at(o) }
  t { Time.at(o).nsec }
  t { Time.at(1, o).nsec }
  t { Time.at(1, o, :millisecond) }
  t { epoch + o }
  t { epoch - o }
  t { Sub.at(0) + o }
end
t { epoch + Sub.at(3) }
t { epoch - Sub.at(3) }
t { Time.at(Sub.at(4)) }
t { Time.at("1") }
t { Time.at(nil) }
t { epoch + nil }
t { epoch + "1" }
# to_int gives an Integer alone
class HalfInt
  def to_int = Rational(7, 2)
end
[-> { Time.at(HalfInt.new) }, -> { Time.at(10) + HalfInt.new }, -> { Time.at(10) - HalfInt.new }].each do |f|
  p f.call
rescue TypeError => e
  puts e.message
end
