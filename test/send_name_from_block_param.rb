# A send by a block's parameter reaches a method whose name no literal spells,
# where the list the block runs over holds names the program builds. It was
# taken for one of the literals, and raised NoMethodError.
# (No literal here may spell a method's name: a spelled one was always found.)
class Config
  BUILT = %w[wid hei].map { |s| :"#{s}th" }

  def self.width(*args) = p(["w", args])
  def self.heith(*args) = p(["h", args])

  def self.pairs(h) = h.each_pair { |name, args| send(name, *args) }
  def self.list(names) = names.each { |name| send(name, 1) }
  def self.indexed(names) = names.each_with_index { |name, i| send(name, i) }
  def self.mapped(parts) = parts.map { |s| "#{s}th" }.each { |name| send(name) }
  def self.values(h) = h.values.each { |name| send(name, :v) }
  def self.nested(names) = names.each { |name| [1, 2].each { |i| send(name, i) } }
  def self.built = BUILT.each { |name| send(name, :built) }
end

wid = "wid"
Config.pairs({ "#{wid}th".to_sym => [1, 2] })
Config.list([:"#{wid}th"])
Config.indexed(["#{wid}th"])
Config.mapped(%w[wid hei])
Config.values({ a: :"#{wid}th" })
Config.nested([:"#{wid}th"])
Config.built

# An instance's method.
class Shape
  def area(k) = p(["a", k])
  def edge(k) = p(["e", k])
  def run(names) = names.each { |name| public_send(name, 3) }
end

Shape.new.run([:"ar#{:ea}"])

# The list a caller hands on: a constant, a Hash filled after it was made, one
# written without braces, and one kept in an instance variable.
HANDED = %w[diw ieh].map { |s| "#{s.reverse}th" }

class Handed
  def initialize(names = nil) = @names = names
  def width(k) = p(["w", k])
  def heith(k) = p(["h", k])
  def list(names) = names.each { |name| send(name, 1) }
  def pairs(h) = h.each_pair { |name, k| send(name, k) }
  def held = @names.each { |name| send(name, 2) }
end

Handed.new.list(HANDED)
filled = {}
filled["#{wid}th".to_sym] = 4
Handed.new.pairs(filled)
Handed.new.pairs("#{wid}th": 5)
Handed.new(["#{wid}th"]).held

Handed.new.list(wid.empty? ? [] : ["#{wid}th"])
Handed.new.list([wid.sub("d", "dth").to_sym])

# A parameter's default, a rest parameter, and lists `||=` and `+=` make.
class Handed
  def default(stem, names = ["#{stem}th"]) = names.each { |name| send(name, 7) }
  def rest(*names) = names.each { |name| send(name, 8) }
  def memo(stem) = (@memo ||= ["#{stem}th"]).each { |name| send(name, 9) }

  def lazy(stem)
    @lazy ||= ["#{stem}th"]
    more = []
    more += ["#{stem}th"]
    kept = nil
    kept ||= ["#{stem}th"]
    @lazy.each { |name| send(name, 10) }
    more.each { |name| send(name, 11) }
    kept.each { |name| send(name, 12) }
  end
end

Handed.new.default(wid)
Handed.new.rest("#{wid}th")
Handed.new.memo(wid)
Handed.new.lazy(wid)

# An element that is a variable, and a list read by the `||=` that keeps it.
word = "#{wid}th"
Handed.new.rest(word)
Handed.new.list([word])
kept = [word]
(kept ||= []).each { |name| Handed.new.send(name, 13) }
spelled = [:list]
spelled &&= ["#{wid}th"]
spelled.each { |name| Handed.new.send(name, 14) }

sym = :"#{wid}th"
[sym].each { |name| Handed.new.send(name, 15) }
[0].map { word }.each { |name| Handed.new.send(name, 16) }
[[0, 17]].to_h { |_, n| [word, n] }.each { |name, n| Handed.new.send(name, n) }

# An iterator of the program's own may hand a value first.
class Hash
  def each_swapped
    each { |k, v| yield v, k }
  end
end

class Handed
  def swapped(h) = h.each_swapped { |name, k| send(name, k) }
end

Handed.new.swapped({ 6 => "#{wid}th" })

# A list of literals, as before.
class Spelled
  def left(k) = p(["l", k])
  def right(k) = p(["r", k])
  def run(names) = names.each { |name| public_send(name, 3) }
end

Spelled.new.run(%i[left right])

# A name nothing answers still raises.
begin
  Config.list([:"#{wid}e"])
rescue NoMethodError
  puts "NoMethodError"
end
