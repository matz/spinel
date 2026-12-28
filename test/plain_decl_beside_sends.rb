# Beside a class whose body only declares: a load, a send and a warn of the
# program's own, a name computed for a send, a block passed on, a super, and
# a constant made private. None of them runs in a class body, so no object
# is a Text ahead of its to_str, and asking for it needs no version cell
# (tools/load_graph_check.sh reads the C for that). What does add a hook is
# in plain_decl_computed_hook.

module Column
  def self.load(text) = text.to_s.split(",")
  def self.count(text) = load(text).size
end

class Channel
  def send(data) = "sent #{data}"
  def method = "GET"
end

class Base
  def name = "base"
end

class Item < Base
  LIMIT = 3
  attr_reader :tag
  def initialize(tag)
    @tag = tag
    super()
  end
  def name = "#{super} item"
  def size = LIMIT
  def read(field) = public_send(field)
end

class Log
  LEVELS = %w[warn info]
  private_constant :LEVELS
  def warn(text) = "#{LEVELS[0]}: #{text}"
end

def build(k) = k.new

def each_twice(list, &block) = list.each(&block)

p Column.count("a,b"), Channel.new.send("x"), Channel.new.method
i = Item.new(:t)
p i.name, i.tag, i.size
each_twice(%w[tag size]) { |f| p i.read(f) }
p Log.new.warn("full")
p build(Channel).send("y")

class Text
  WORD = "text"
  attr_reader :seen
  def to_str = WORD
end
def pick(i) = [build(Text), "s", 3][i]
p "a" + pick(0), "b" + pick(1)
