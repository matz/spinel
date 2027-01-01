# Two defs of method_missing under one `if` that did not run: the error is the
# one of the call that found no method. (It named method_missing.)
def report
  yield
rescue NameError => e
  p [e.class, e.message, e.name]
  p e.args if e.is_a?(NoMethodError)
end

class Off
  if ARGV.size > 0
    def method_missing(name, *args) = 1
    def method_missing(name, *args) = 2
  end

  def with_args = lent(3)
  def bare = lent
  private def hidden(x) = x
end

class Sub < Off
end

report { Off.new.lent(2) }
report { Off.new.__send__(:lent, 2) }
report { Off.new.with_args }
report { Off.new.bare }
report { Off.new.hidden(1) }
report { Sub.new.lent(2) }

class Side
  if ARGV.size > 0
    def self.method_missing(name, *args) = 1
    def self.method_missing(name, *args) = 2
  end
end

report { Side.lent(2) }

module Mixed
  if ARGV.size > 0
    def method_missing(name, *args) = 1
    def method_missing(name, *args) = 2
  end
end

class Plain
  include Mixed
end

class Up
  def method_missing(name, *args) = [:up, name, args]
end

class Under < Up
  include Mixed
end

report { Plain.new.lent(2) }
p Under.new.lent(2)

class On
  if ARGV.empty?
    def method_missing(name, *args) = 1
    def method_missing(name, *args) = name == :ok ? args : super
  end
end

p On.new.ok(1)
report { On.new.lent(2) }
