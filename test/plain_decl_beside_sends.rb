# Words that define methods, beside classes whose bodies only declare: a load
# or a send of the program's own, a name computed for a send, a block passed
# on. None of them runs in a class body, and one that adds a hook is seen.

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

def each_twice(list, &block) = list.each(&block)

p Column.count("a,b"), Channel.new.send("x"), Channel.new.method
i = Item.new(:t)
p i.name, i.tag, i.size
each_twice(%w[tag size]) { |f| p i.read(f) }

$log = []
class Watched; end
hook = :define_singleton_method
hook.to_proc.call(Watched, :inherited) { |k| $log << (k.new.tag rescue :none) }

class Kid < Watched
  def tag = :early
  def tag = :late
end
p $log, Kid.new.tag
