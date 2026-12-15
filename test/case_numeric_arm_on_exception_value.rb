require "date"

class Tag
  def jd = 1

  def ===(other)
    case other
    when Numeric then other.to_i
    when Tag then other.jd
    else :other
    end
  end
end

def widen(value)
  case value
  when Numeric then value.to_i
  else :other
  end
end

p Tag.new === RuntimeError.new("x")
p Tag.new === Regexp.new("a")
p Tag.new === Time.at(0)
p widen(RuntimeError.new("x"))
p widen(/a/)
p widen(Time.at(0))
d = Date.new(2020, 1, 2)
p d === RuntimeError.new("x")
p d === /a/
p d === Time.at(0)
p d === d.jd

def exception_to_i(value) = value.to_i
def regexp_to_i(value) = value.to_i

begin
  exception_to_i(RuntimeError.new("x"))
rescue NoMethodError => e
  puts e.message
end
begin
  regexp_to_i(/a/)
rescue NoMethodError => e
  puts e.message
end
