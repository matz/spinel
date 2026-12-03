# defined? of a call, or of an Array or Hash literal, is nil when an
# operand it asks of is not defined (an unset instance variable, an
# unknown constant or method), as CRuby checks each one.
def id(v = nil, *r, **k) = v

p defined?(id(1))
p defined?(id(@u))
p defined?(puts(@u))
p defined?([@u])
p defined?(!id(@u))
p defined?(!@u)
p defined?({a: @u})
p defined?({@u => 1})
p defined?(id(a: @u))
p defined?(id(*@u))
p defined?(id(*[@u]))
p defined?(id($zz))
p defined?(id(Zz))
p defined?(id(nope))
p defined?(id(nope(1)))
p defined?(id(1.zork))
p defined?(id(@u.to_s))
p defined?(id(1 + @u))
p defined?(id((@u)))
p defined?(id([1, [2, @u]]))
p defined?(id(id(@u)))
p defined?(@v.foo(@u))
p defined?([nope])

# operands CRuby does not ask of
p defined?(id(@u ? 1 : 2))
p defined?(id("#{@u}"))
p defined?(id(&@u))
p defined?(id { @u })
p defined?([1, 2])
p defined?(id(x = 1))

# operands that are defined
def m
  p defined?(id(__method__))
  p defined?(id(block_given?))
  p defined?(id(self))
end
m
p defined?(id(rand))
p defined?(id(Integer("1")))
p defined?(id(format("%d", 1)))
p defined?(id(caller))
p defined?(id(Object.new))
p defined?(id(String))
p defined?(id(ARGV, $stdout, $0))
p defined?(id(nil, true, 1.0, :s, "s", 1..2, /r/))
p defined?(id(->{ }))
p defined?(id(__FILE__, __LINE__))
p defined?(id(Float::INFINITY))
p defined?(id(Float::NOPE))
p defined?(puts(1, [2, {a: 3}]))
x = [1]
p defined?(id(*x, **{}))
p defined?([*x, x])

@u = 1
p defined?(id(@u))
p defined?([@u])
p defined?({a: @u})
