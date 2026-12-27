# A send of a writer's name with a block: an alias of a method that takes one
# is given it, and an attribute's plain write is not, by a name written out,
# held in a local or built when it runs.
class Row
  attr_reader :log
  def store(v, &b) = @log = [v, b&.call]
  alias size= store
  alias_method :width=, :store
  alias depth= size=
end
class Sub < Row
end
class Plain
  attr_accessor :color
  attr_writer :shade
  alias tint= color=
  alias tint color
  def shade = @shade
end
class Other
  def ping = 1
end
def put(t, s, &b) = t.public_send(s, 7, &b)
def put_lit(t, s) = t.public_send(s, 7) { 8 }
def put_built(t, s) = t.public_send("#{s}=", 5) { 6 }
[Row.new, Sub.new].each do |t|
  %w[size width depth].each do |s|
    put(t, "#{s}=") { 9 }
    p t.log
    put_lit(t, "#{s}=")
    p t.log
    put_built(t, s)
    p t.log
    put(t, "#{s}=")
    p t.log
  end
end
[Plain.new, Other.new].each do |t|
  %w[color shade tint].each do |s|
    r = begin
      put_built(t, s)
      t.public_send("#{s}=", 4) { 3 }
      t.is_a?(Plain) ? [t.color, t.shade] : 0
    rescue NoMethodError => e
      e.class
    end
    p r
  end
end
# (a writer's name that some class aliases and another holds an attribute of)
class Attr
  attr_accessor :size
end
def put_any(t, s) = t.public_send(s, 7) { 8 }
t = [Row.new, Attr.new][ARGV.size]
put_any(t, "size=")
p t.is_a?(Row) ? t.log : t.size
