# A send of a writer whose accessor is gone, on a value of two classes.
def failure
  yield
rescue NameError => e
  e.name
end
class Writer
  attr_writer :x
end
class Other
  def x=(v)
  end
end
name = [:x=, :other][ARGV.size]
o = Writer.new
class Writer; remove_method :x=; end
p failure { o.send(name, 5) }
o = Other.new
p o.send(name, 6)
