# Class bodies' macros beside a send of a built writer's name (`"#{option}="`):
# the send is of no macro, and binds no constant.
class Base
  def self.max(n)
    define_method(:limit) { n }
  end
  def self.also(name)
    alias_method(:shown, name)
  end
  def limit = 1
  def show = "show #{limit}"
  def hide = "hide"
  def shown = show
end
class Small < Base
  max 3
  also :hide
end
class Tiny < Small
  max 0
end
class Host
  class << self
    attr_accessor :port, :name_of
    def put(option, value) = __send__("#{option}=", value)
    def put_sym(option, value) = public_send(:"#{option}=", value)
  end
  attr_accessor :level
  def fill(h) = h.each { |k, v| send("#{k}=", v) }
  def writer(k) = method("#{k}=")
end
Host.put(:port, 5)
Host.put_sym("name_of", "host")
h = Host.new
h.fill({ level: 2 })
p Host.port, Host.name_of, h.level
h.writer(:level).call(4)
p h.level
[Base, Small, Tiny].each { |k| p [k.new.limit, k.new.shown] }
