# A bare call in a method of a reopened Array or Hash runs a subclass's own method of the name.
class Array
  def me = 1
  def with(a) = [:base, a]
  def twice = [me, with(2)]
  def shut = me
end
class Loud < Array
  def me = :loud
  def with(a) = [super, :loud]
end
class Shy < Array
  private def me = :shy
end
class Hash
  def me = 1
  def twice = me
end
class Tagged < Hash
  attr_reader :me
  def initialize
    super
    @me = :tagged
  end
end
p Loud.new.twice, [0].twice, Shy.new.shut
p Tagged.new.twice, { a: 1 }.twice

# inside defined? the bare call stays as written
class Array
  def vis = 1
  def seen = defined?(vis)
  def run = vis
end
class Veiled < Array
  private def vis = 2
end
p [Veiled[1].seen, [1].seen, Veiled[1].run, [1].run]
