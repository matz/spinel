# A block or a Proc handed with `&` to instance_eval, instance_exec,
# class_eval or class_exec on a class or a module runs with that class as
# self: a receiverless call reaches its class methods, an instance
# variable is the class's own, and `self` is the class.
def helper(x) = "helper #{x}"

module Config
  @values = {}
  def self.values = @values
  def self.time_zone(name)
    @values[:time_zone] = name
  end
  def self.configure(&block)
    self.instance_eval(&block)
  end
  def self.configure_exec(&block)
    self.instance_exec(&block)
  end
  def self.configure_named(&block)
    Config.instance_eval(&block)
  end
  def self.configure_bare(&block)
    instance_eval(&block)
  end
  def self.configure_with(arg, &block)
    instance_exec(arg, &block)
  end
end

Config.configure do
  time_zone "Asia/Tokyo"
end
puts "time_zone: #{Config.values[:time_zone].inspect}"
Config.configure_exec { time_zone "UTC" }
puts "time_zone: #{Config.values[:time_zone].inspect}"
Config.configure_named { time_zone "Europe/Paris" }
puts "time_zone: #{Config.values[:time_zone].inspect}"
Config.configure_bare { time_zone "America/Lima" }
puts "time_zone: #{Config.values[:time_zone].inspect}"
r = Config.configure do
  @extra = helper(1)
  [self, @values.size, @extra]
end
p r
p Config.instance_variable_get(:@extra)
p(Config.configure_with(5) { |n| time_zone("zone #{n}"); n * 2 })
p Config.values

# a class, and `instance_eval(&block)` with no receiver
class Settings
  @values = {}
  def self.values = @values
  def self.time_zone(name)
    @values[:time_zone] = name
  end
  def self.configure(&block)
    instance_eval(&block)
  end
end
Settings.configure do
  time_zone "Asia/Tokyo"
end
puts "time_zone: #{Settings.values[:time_zone].inspect}"

# class_eval and class_exec of a Proc, on a subclass too: each class's own
class Base
  @log = []
  class << self
    attr_reader :log
    def note(s) = (@log ||= []) << "#{name}: #{s}"
    def setup(&b) = class_eval(&b)
    def setup_exec(x, &b) = class_exec(x, &b)
  end
end
class Sub < Base
end
Base.setup { note "base" }
Sub.setup { note "sub" }
Sub.setup_exec(2) { |n| note "sub #{n}" }
p Base.log
p Sub.log

# a stored Proc, run on two classes
stored = proc { note "stored"; self }
p Base.instance_eval(&stored)
p Sub.instance_exec(&stored)
p Base.class_eval(&stored)

# a Proc run on a class and on an object, and one also yielded
class Obj
  def note(s) = "obj #{s}"
end
both = proc { note "both" }
p Base.instance_eval(&both)
p Obj.new.instance_eval(&both)

def run_yield
  yield
end
def note(s) = "main #{s}"
y = proc { note "y" }
p run_yield(&y)
p Base.instance_eval(&y)
p y.call

v = Base.instance_exec(3) do |n|
  next note("early #{n}") if n > 2
  :late
end
p v
p Base.log
