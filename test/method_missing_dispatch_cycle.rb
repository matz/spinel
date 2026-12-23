# method_missing reads through `[]`, whose `super(k.to_sym)` on a boxed key
# may call method_missing again
class Options < Hash
  alias_method :_get, :[]
  def [](key) = super(key.to_sym)
  def method_missing(m, arg = nil) = m.end_with?("=") ? (self[m.name.chomp("=").to_sym] = arg) : self[m]
  def respond_to_missing?(n, p) = true
end
class Inheritable < Options
  def initialize(parent = nil)
    @parent = parent
    if @parent.kind_of?(Options)
      super() { |h, k| @parent._get(k) }
    elsif @parent
      super() { |h, k| @parent[k] }
    else
      super()
      @parent = {}
    end
  end
end
a = Options.new
a.x = 1
b = Inheritable.new(a)
p b[:x], b.x, a["x"], a.y
p Inheritable.new({ y: 2 })[:y], Inheritable.new.z

# the same through a second method
class Table
  def initialize = @h = { x: 1 }
  def fetch(k) = look(k)
  def look(k) = @h[k.to_sym]
  def method_missing(m, a = nil) = fetch(m)
end
t = Table.new
h = Hash.new { |_, k| t.fetch(k) }
p h[:x], t.x, t.fetch("x")
