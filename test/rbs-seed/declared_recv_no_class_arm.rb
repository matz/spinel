# spinel: rbs-seed-run
# A receiver a signature declares a Hash holds no Class object, even where
# its facts say a builtin's subclass may reach it: the class sits in the
# array the receiver is read from. `@env[k]` and `env[k]` are an index on
# the Hash, and the subclass's maker (`DrcPage[k]`, `DrcTable[k]`) is no
# part of what they answer, which contradicted the declared return.
class DrcPage < Array
end
class DrcTable < Hash
end
class DrcName < String
end

class DrcArrHeaders
  def initialize(env)
    @env = env
  end

  def [](key)
    @env[key]
  end

  def self.get(env, key)
    env[key]
  end
end

class DrcHashHeaders
  def initialize(env)
    @env = env
  end

  def [](key)
    @env[key]
  end

  def self.get(env, key)
    env[key]
  end
end

class DrcMaker
  def self.make(k, s)
    k.new(s)
  end
end

av = [{ "A" => "x" }, DrcPage]
puts DrcArrHeaders.new(av[0])["A"]
puts DrcArrHeaders.get(av[0], "A")
p DrcArrHeaders.get(av[0], "B")
hv = [{ "A" => "y" }, DrcTable]
puts DrcHashHeaders.new(hv[0])["A"]
puts DrcHashHeaders.get(hv[0], "A")
# a receiver no signature declares still takes the class's maker
nv = [{ "A" => "z" }, DrcName]
p DrcMaker.make(nv[1], "nm"), DrcMaker.make(nv[1], "nm").class
