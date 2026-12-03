class Tag
  attr_reader :name
  def initialize(name) = @name = name
end

class Safe < String
  def initialize(s, tag)
    super(s)
    @tag = tag
    @safe = true
  end

  def tag = @tag
  def safe? = @safe

  def []=(i, v)
    super(i, v.to_s.upcase)
  end

  def wrap = yield(self)
end

class Box
  include Enumerable
  def initialize(*xs) = @xs = xs
  def each(&b) = @xs.each(&b)
end

s = Safe.new("abc", Tag.new("b"))
s[0] = "x"
p s, s.tag.name, s.safe?
p s.wrap { |t| t.tag.name + t }

strs = [s, Safe.new("de", Tag.new("i"))]
strs.each { |t| p [t, t.tag.name] }
p strs.map(&:size)
p Box.new(*strs).map { |t| t.tag.name }

tags = Box.new(Tag.new("p"), Tag.new("q"))
p tags.map(&:name)
p tags.find { |t| t.name == "q" }.name
p tags.to_a.map { |t| t.public_send(:name) }

def fwd(m, *a, **k) = k.empty? ? a.first.public_send(m) : a.first.public_send(m, **k)
p fwd(:name, Tag.new("r"))
p fwd(:tag, s).name
