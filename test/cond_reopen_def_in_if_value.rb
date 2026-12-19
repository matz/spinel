# a def in a reopening under an if whose value is used (written, or called
# on) takes effect only where the branch runs, as the statement's does

class Foo
end
(if ARGV.size > 99
  class Foo
    def inspect = "foo!"
  end
end).tap { }
p Foo.new.inspect == "foo!"

class Bar
end
x = (if ARGV.size > 99
  class Bar
    def inspect = "bar!"
    def to_s = "bar"
  end
end)
p Bar.new.inspect == "bar!", Bar.new.to_s == "bar", x

class Baz
end
y = (unless ARGV.size > 99
  class Baz
    def inspect = "baz!"
  end
  :ran
end)
p Baz.new.inspect, y

class Qux
end
z = if ARGV.size > 99
  class Qux
    def to_s = "qux"
  end
end
p Qux.new.to_s == "qux", z
