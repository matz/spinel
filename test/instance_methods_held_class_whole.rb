# spinel: defer-refusals
# The method list of a class held in a value, asked first before the class is there: who holds a class whose one body
# runs nothing else holds it whole
module Reg
  @mods = {}
  class << self
    def register(uri, k) = @mods[uri] = k
    def run(uri, form = :own)
      k = @mods[uri] or return []
      list = form == :own ? k.instance_methods(false) : k.private_instance_methods(false)
      list.map(&:to_s).sort
    end
    def call(uri, name, *args) = @mods[uri].new.method(name).call(*args)
  end
end
class Inner
  def q = Reg.run("none")
end
Reg.register("i", Inner)
p Inner.new.q, Reg.run("i")

module Extra
  def extra = 1
end
class Tools
  include Extra
  LIMIT = 3
  NAMES = ["a", :b, 1.5].freeze
  attr_accessor :state
  def initialize
    @state = 0
  end
  def shout(s) = s.upcase
  def low(s) = s.downcase
  def later_private = 1
  private :later_private
  protected def prot = 2
  private

  def hid = 1
end
class More < Tools
  def more = 1
  public
  def again = 2
end
class Empty < Tools
end
Reg.register("t", Tools)
Reg.register("m", More)
Reg.register("e", Empty)
p Reg.run("t"), Reg.run("t", :private), Reg.run("m"), Reg.run("m", :private), Reg.run("e"), Reg.run("i")
puts Reg.call("t", "shout", "x"), Reg.call("m", "low", "X"), Reg.call("m", "extra")

# nil reads as false
$late = nil
def own = $late ? [$late.instance_methods(nil).sort, $late.private_instance_methods(nil)] : []
p own
class Late
  def one = 1
  def two = 2
  private def hid = 3
end
$late = Late
p own
