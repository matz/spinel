# What only Time answers (utc, getutc, local, ...) is a Time: not the
# receiver or an argument as they came, but a Time subclass's instance, a
# zone object the Time holds and a program's own method of the name stay.
class Stamp < Time
  def tag = "stamp"
end
class Clock
  def utc = Label.new("clock")
  def self.local(x) = Label.new("local #{x}")
end
class Label
  def initialize(s) = @s = s
  def tag = "label #{@s}"
end
class Plain
  def tag = "plain"
end

def pick(n)
  case n
  when 0 then Time.at(0)
  when 1 then Stamp.at(0)
  when 2 then Clock.new
  else Plain.new
  end
end

def show(x)
  puts(x.respond_to?(:tag) ? x.tag : x.year)
end

show(pick(0).utc)
show(pick(1).utc)
show(pick(1).getutc)
show(pick(2).utc)
begin
  pick(3).utc
rescue NoMethodError
  puts "no utc"
end
[Time, Stamp, Clock].each { |k| show(k.local(2020)) }
show(Stamp.utc(2021))
show(Stamp.gm(2022))
show(Time.mktime(2023))

t = pick(1)
u = t.gmtime
puts u.equal?(t)
puts [Time.at(5), Stamp.at(6)].map { |e| e.getgm }.map { |e| e.class.name + e.sec.to_s }.join(",")
