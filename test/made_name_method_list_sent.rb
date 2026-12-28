# The names a list called by a made name answers, each carried to a send in
# its own way, beside an object that hands the calls it lacks to its class and
# a block that is a Symbol or a Proc.
class Desk
  class << self
    attr_accessor :features
    def fmt(x) = "f#{x}"
    def ask(name) = send(name, false)
  end

  def initialize(*) = nil

  def method_missing(name, *args)
    if self.class.respond_to?(name)
      self.class.send(name, *args)
    else
      super
    end
  end

  def respond_to_missing?(name, include_private = false)
    self.class.respond_to?(name) || super
  end

  def own_thing = "own_thing"
  def other_thing = "other_thing"
end

class Holder
  attr_accessor :nm
  def initialize(o, n) = (@o = o; @n = n)
  def go = @o.public_send(@n)
  def go_nm = @o.public_send(@nm)
end

Pair = Struct.new(:o, :n) { def go = o.public_send(n) }

def pick(i) = [:size, ->(x) { x.to_s.size }, :own_thing][i]
def visit(list, &blk) = list.map(&blk)
def param(o, n) = o.public_send(n)
def key(o, n: :to_s) = o.public_send(n)
def rest(o, *ns) = ns.map { |n| o.public_send(n) }

kind = "INSTANCE_METHODS".downcase.to_sym
desk = [Desk.new, 3][0]
puts desk.fmt(1)
names = Desk.ask(kind).select { |n| n.to_s.end_with?("_thing") }.sort
p names
by_size = {}
names.each { |n| by_size[n.to_s.size] = n }

p Holder.new(desk, names[1]).go
h = Holder.new(desk, nil)
h.nm = names[0]
p h.go_nm
p Pair.new(desk, by_size[9]).go
p param(desk, by_size.fetch(11))
p key(desk, n: names.last)
p rest(desk, *names)
p visit(["ab", "c"], &pick(0)), visit([10], &pick(1)), visit([desk], &pick(2))
p names.map { |n| desk.public_send(n) }

begin
  desk.public_send("LACKING".downcase)
rescue NoMethodError => e
  puts e.message
end
