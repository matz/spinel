# Class methods that build an object, each reached by a subclass's own through super.
class P1 < Struct.new(:x, :y)
  def self.create(*a, **k, &b) = new(*a, **k, &b)
  def self.from_h(h) = new(*members.map { |m| h[m] })
  def self.[](*a) = new(*a)
  def +(o) = self.class.new(x + o.x, y + o.y)
  def self.zero = allocate.tap { |o| o.x = 0 }
  def self.default = @default ||= new(9, 9)
end
class Q1 < P1
  def self.create(*a, **k, &b) = super
  def self.from_h(h) = super(h.transform_keys(&:to_sym))
  def self.[](*a) = super
  def self.zero = super
  def self.default = super
  def +(o) = super
end
p Q1.create(1, 2), Q1.from_h("x" => 1, "y" => 2), Q1[3, 4], Q1.zero, Q1.default, P1.default, Q1.default.equal?(Q1.default)
p Q1[1, 2] + Q1[3, 4], P1[1, 1] + Q1[2, 2]
class Err2 < StandardError
  def self.wrap(e) = new("wrapped: #{e.message}").tap { |x| x.set_backtrace([]) }
  def self.raise_it(*args) = raise(self, *args)
  def self.build(msg = "dflt", **o) = o.empty? ? new(msg) : new(msg + o.inspect)
  def self.===(o) = super || o.message == "special"
end
class Sub2 < Err2
  def self.wrap(e) = super
  def self.raise_it(*args) = super
  def self.build(msg = "sub", **o) = super
end
p Sub2.wrap(RuntimeError.new("q")), Sub2.build, Sub2.build("m", a: 1)
begin; Sub2.raise_it("boom"); rescue Sub2 => e; p e; end
begin; raise "special"; rescue Sub2 => e; p e; end
class Reg3
  class << self
    def inherited(k) = (super; (@subs ||= []) << k)
    def subs = @subs || []
    def build(*a) = new(*a).freeze
    def make(...) = new(...)
  end
  attr_reader :a
  def initialize(a = 0) = @a = a
end
class R13 < Reg3
  class << self
    def build(*a) = super
    def make(...) = super
  end
end
class R23 < R13
  def self.make(n) = super(n + 1)
end
p Reg3.subs, R13.subs, R13.build(3).class, R23.build(4).a, R23.make(5).a, R23.make(5).class, R13.make.a, R23.build.frozen?
Pt4 = Struct.new(:x, :y, keyword_init: true) do
  def self.at(x:, y: 0) = new(x: x, y: y)
  def self.parse(s) = s.split(";").map { |q| new(x: q.to_i, y: 1) }
  def scale(n) = with_x(x * n)
  def with_x(v) = self.class.new(**to_h, x: v)
end
class Pq4 < Pt4
  def self.at(x:, y: 5) = super
  def self.parse(s) = super
  def scale(n) = super
end
p Pq4.at(x: 1), Pq4.at(x: 1, y: 2), Pq4.parse("1;2"), Pq4.at(x: 3).scale(2), Pt4.at(x: 1)
