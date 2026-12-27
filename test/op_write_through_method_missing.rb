# `x op= v` where x's class has no such operator goes to its method_missing, and a nil x raises

class Rec
  attr_reader :log
  def initialize(log) = @log = log
  def method_missing(name, *args) = Rec.new("#{@log}#{name}#{args[0]}")
  def respond_to_missing?(name, priv = false) = true
end

class Plain
  def +(o) = self
end

class Slots
  def initialize = @r = Rec.new("i")

  def run
    @r += 1
    @r <<= 2
    @r.log
  end

  def shared
    @@c = Rec.new("c")
    @@c -= 3
    @@c.log
  end

  def missing(set)
    @m = (set ? Rec.new("m") : nil)
    @m <<= 4
    @m.log
  rescue NoMethodError => e
    e.message
  end

  def plain(set)
    @@p = (set ? Plain.new : nil)
    @@p += 1
    @@p.class
  rescue NoMethodError => e
    e.message
  end

  def unset
    $late += 1
    $late.log
  rescue NoMethodError => e
    e.message
  end
  def set = $late = Rec.new("g")
end

r = Rec.new("l")
r += 1
r *= 2
puts r.log

s = Slots.new
puts s.run, s.shared
puts s.missing(true), s.missing(false)
p s.plain(true)
puts s.plain(false)
puts s.unset
s.set
puts s.unset

# a variable that holds an object or a number
[Rec.new("b"), 3].each do |x|
  x += 1
  puts x.is_a?(Rec) ? x.log : x
end
