# Copies of a class method that ends in `new`: a subclass whose initialize takes other types, or other counts, and whose
# ivars widen the parent's; a Struct, an exception, a value-like class
class Base
  attr_accessor :v, :w
  def initialize(v = 0)
    @v = v
    @w = 1
  end
  def self.label = "base"
  def self.make(v)
    puts "make #{label}"
    new(v)
  end
  def self.none = new
  def self.two(a, b) = new(a, b)
  def show = "#{self.class} #{v.inspect} #{w.inspect}"
end
class StrV < Base
  def self.label = "strv"
  def initialize(v = "d")
    super(v.to_s * 2)
    @w = "w"
    @z = 1.5
  end
  attr_reader :z
end
class Wide < Base
  def self.label = "wide"
  def initialize(a = nil, b = 2)
    super(a)
    @w = [a, b]
  end
end
class Kw < Base
  def self.label = "kw"
  def initialize(v, k: 3)
    super(v)
    @w = { k: k }
  end
end
class Err < StandardError
  def self.label = "err"
  def self.build(m)
    puts label
    new(m)
  end
end
class Err2 < Err
  def self.label = "err2"
  def initialize(m) = super("<#{m}>")
end
Pt = Struct.new(:x, :y) do
  def self.label = "pt"
  def self.at(a, b)
    puts label
    new(a, b)
  end
end
class Pt3 < Pt
  def self.label = "pt3"
end
[Base, StrV, Wide, Kw].each do |k|
  puts k.make(3).show
  begin
    puts k.none.show
  rescue ArgumentError => e
    puts "#{k} #{e.message}"
  end
  begin
    puts k.two(1, 2).show
  rescue ArgumentError => e
    puts "#{k} #{e.message}"
  end
end
p StrV.make(1).z
p Wide.make(nil).w
p Kw.make(1).w[:k]
[Err, Err2].each { |k| e = k.build("m"); p [e.class, e.message] }
begin
  raise Err2.build("x")
rescue Err => e
  p e
end
[Pt, Pt3].each { |k| q = k.at(1, 2); p q, q.class, q.x + q.y }
p Pt3.at(3, 4).y
GC.start
objs = 200.times.map { |i| StrV.make(i) if i % 50 == 0 }.compact
GC.start
p objs.map(&:v)
