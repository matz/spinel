# A class method that a class body calls with a block, and whose
# define_method blocks read that block: they run later, and read one Proc.
class Config
  def self.settings = (@settings ||= {})
  def self.setting(name, default: nil, &conv)
    settings[name] = default
    define_method(name) { @values.fetch(name) { self.class.settings[name] } }
    define_method("#{name}=") { |v| @values[name] = conv ? conv.call(v) : v }
  end
  def initialize = @values = {}
  setting :host, default: "localhost"
  setting(:port, default: 80) { |v| Integer(v) }
end
c = Config.new
c.port = "8080"
c.host = "example"
p c.port, c.host, Config.settings

class Row
  def self.attribute(name, &blk)
    define_method(name) { instance_exec(&blk) }
  end
  def initialize(n) = @n = n
  attribute(:double) { @n * 2 }
  attribute(:label) { "n=#{@n} #{double}" }
end
p Row.new(4).label

# the forms a read takes, and no block given
class Forms
  def self.conv(name, &b)
    define_method(name) { |x| b.(x) }
    define_method("#{name}_all") { |xs| xs.map(&b) }
    define_method("#{name}?") { !b.nil? }
    define_method("#{name}_proc") { b }
  end
  b = 7
  conv(:up) { |s| s.upcase }
  conv(:len) { |s| s.size }
  conv :none
  p b
end
f = Forms.new
p f.up("a"), f.len("abc"), f.up_all(%w[x y]), f.len_all(%w[x yy]), f.up?, f.none?
p f.up_proc.equal?(f.up_proc), f.up_proc.lambda?
begin
  f.none("a")
rescue NoMethodError => e
  puts e.message
end

# kept by the class too
class Hooked
  def self.hooks = (@hooks ||= {})
  def self.on(name, &b)
    hooks[name] = b
    define_method(name) { |x| b.call(x) }
  end
  on(:a) { |x| x + 1 }
  on(:b) { |x| x.to_s }
end
h = Hooked.new
p h.a(1), h.b(2), Hooked.hooks[:a].call(4)

# extended, and called from two classes
module Dsl
  def field(name, &conv)
    if conv
      define_method("#{name}=") { |v| instance_variable_set("@#{name}", conv.call(v)) }
    else
      define_method("#{name}=") { |v| instance_variable_set("@#{name}", v) }
    end
    define_method(name) { instance_variable_get("@#{name}") }
  end
end
class A
  extend Dsl
  field(:n) { |v| v.to_i }
  field :s
end
class B
  extend Dsl
  field(:n) { |v| v.to_s * 2 }
end
a = A.new
b = B.new
a.n = "4"
a.s = :x
b.n = 5
p a.n, a.s, b.n
