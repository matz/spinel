# A block handed to a call no method answers reaches method_missing(name, *args, &block), which may keep it, and
# another instance_exec can run it on an object of another class: its ivar write lands on that object.
class Record
  def initialize(n)
    @n = n
  end
end

class Proxy
  def initialize(options)
    @options = options
  end

  def options = @options

  def method_missing(name, *args, &block)
    @options[name] = block
  end
end

class Invoker
  def initialize(callback)
    @callback = callback
  end

  def run(record) = record.instance_exec(&@callback)
end

class Holder
  def setup(proxy)
    proxy.before { @seen = :holder }
  end

  def seen = @seen
end

class Yielder
  def method_missing(name, *args)
    yield
  end
end

class Runner
  def go
    Yielder.new.ping { @ran = :runner }
    @ran
  end
end

proxy = Proxy.new({})
proxy.after { @hit = 1 }
record = Record.new(1)
Invoker.new(proxy.options[:after]).run(record)
p record.instance_variables
p record.instance_variable_get(:@hit)

holder = Holder.new
holder.setup(proxy)
proxy.options[:before].call
p holder.seen

p Runner.new.go
