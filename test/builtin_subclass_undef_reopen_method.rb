# An undef in a Hash or Array subclass of a method the program's reopening
# of Hash or Array adds: a receiver that may be the builtin or the subclass
# raises NoMethodError for the subclass, and respond_to? is false for it.

class Hash
  def shout! = :hash_shout
end

class Ind < Hash
  undef :shout!
end

class Back < Ind
  def shout! = :back_shout
end

class Array
  def yell = :array_yell
end

class Quiet < Array
  undef :yell
end

def shout(h)
  h.shout!
rescue NoMethodError => e
  e.message
end

def yell(a)
  a.yell
rescue NoMethodError => e
  e.message
end

i = Ind.new
i[:a] = 1
p shout({})
p shout(i)
p shout(Back.new)
p shout(i.dup)
p yell([1])
p yell(Quiet.new([1]))

vals = [{}, i, Back.new, [1], Quiet.new]
p vals.map { |v| v.respond_to?(:shout!) }
p vals.map { |v| v.respond_to?(:yell) }
p i.respond_to?(:shout!)
p Back.new.respond_to?(:shout!)
p Quiet.new.respond_to?(:yell)
p defined?(i.shout!)
p defined?(Back.new.shout!)
p i.to_a
