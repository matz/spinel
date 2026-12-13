# `new` with keywords on a Class value lays each class's arguments out from
# the call's own nodes. The switch has an arm for every class whose value
# escapes (here through const_named), while the call's argument reaches only
# the classes its class facts list; a class whose parameter an RBS signature
# pins to String keeps that type. The argument, a Store, was converted to
# String for that class's arm and the program was refused. The arm is left
# out instead, as the positional arms leave out a class whose parameters
# cannot hold the arguments (ctor_arm_incompat). A Class value of any class
# (const_get) reaches a user `self.new` the same way.
class Store; end

class BaseProxy
  def self.proxies
    @@proxies ||= []
  end

  def self.inherited(klass)
    super
    proxies << klass
  end

  def self.lookup(store)
    proxies.find { |proxy| proxy.handle?(store) }
  end

  def initialize(store, mode: 0)
    @store = store
    @mode = mode
  end

  def mode
    @mode
  end
end

class StoreProxy < BaseProxy
  def self.handle?(store)
    store.is_a?(Store)
  end
end

# an initialize whose parameter the signature pins
class Config
  #: (?String name, ?mode: Integer) -> void
  def initialize(name = "", mode: 0)
    @name = name
  end

  def name
    @name
  end
end

# a user `self.new` whose parameter the signature pins
class Label
  #: (String text, ?mode: Integer) -> String
  def self.new(text, mode: 0)
    "label:" + text
  end
end

def const_named(name)
  case name
  when "Config" then Config
  when "Label" then Label
  when "StoreProxy" then StoreProxy
  end
end

store = Store.new
proxy = BaseProxy.lookup(store)
wrapped = proxy.new(store, mode: 2)
p wrapped.class
p wrapped.mode
p Config.new("c").name
p Label.new("x")
p const_named("Config")
p const_named("Label")
klass = Object.const_get(ARGV[0] || "StoreProxy")
p klass.new(store, mode: 3).mode
