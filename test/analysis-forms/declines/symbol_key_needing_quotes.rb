# The class-body macro form declines: Hash#inspect of a Symbol key CRuby
# prints quoted (one ending in `=`, `"name=": 1`).
class Foo
  def self.declare(**opts)
    attr_reader(opts.inspect.include?('"') ? :quoted : :bare)
  end
  declare("name=": 1)
end
f = Foo.new
f.instance_variable_set(:@quoted, 1)
p f.quoted
