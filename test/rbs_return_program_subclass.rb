class Opts < Hash
  def [](key) = super(key.to_s)
  def extractable? = true
end

class Stack < Array
  def top = last
end

class Name < String
  def shout = upcase + "!"
end

class Bag
  #: (Array[untyped]) -> Hash[untyped, untyped]
  def pick(list)
    list.last.is_a?(Hash) && list.last.extractable? ? list.pop : {}
  end

  #: (Array[untyped]) -> Array[untyped]
  def stack_of(list) = list.pop

  #: (Array[untyped]) -> String
  def name_of(list) = list.pop

  #: (Hash[untyped, untyped]) -> untyped
  def look(h) = h[:a]
end

class Hash
  def extractable? = false
end

opts = Opts.new
opts["a"] = 1
bag = Bag.new
got = bag.pick([opts])
p got.class
p got[:a]
p bag.pick([{ a: 2 }]).class

s = Stack.new
s << 3 << 4
back = bag.stack_of([s])
p back.class
p back.top

n = Name.new("bo")
back_n = bag.name_of([n])
p back_n.class
p back_n.shout

p bag.look(opts)

class Unrelated < Hash; end

#: (Hash[Symbol, Integer], Integer) -> Hash[Symbol, Integer]
def bump(h, i)
  h[:a] = h[:a] + i
  h
end

counts = { a: 0 }
3.times { |i| bump(counts, i) }
p counts
p Unrelated.new.class
