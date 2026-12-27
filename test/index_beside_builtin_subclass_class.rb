# rbs_inline: enabled
# A `[]` on a value that may be a Hash, an Array, a String, a Proc or a program's own object, held beside the Class
# object of a class below Array or of Dir: an index, not a class method of that class, in a method a signature says
# returns a String.
class Page < Array
end

class Env
  def initialize(h) = @h = h
  def [](k) = @h.fetch(k)
end

class Headers
  # @rbs env: untyped
  def initialize(env)
    @env = env
  end

  # @rbs key: untyped
  # @rbs return: String?
  def [](key)
    @env[key]
  end

  # @rbs key: untyped
  # @rbs return: String?
  def get(key)
    return @env[key] if key
    "none"
  end
end

vals = [{ "A" => "x" }, Page]
p Headers.new(vals[0])["A"], Headers.new(vals[0])["B"]
vals = [["y", "z"], Page]
p Headers.new(vals[0])[1], Headers.new(vals[0]).get(0), Headers.new(vals[0]).get(nil)
vals = ["uvw", Page]
p Headers.new(vals[0])[1]
vals = [Env.new({ "A" => "own" }), Page]
p Headers.new(vals[0])["A"]
vals = [->(k) { k + "!" }, Page]
p Headers.new(vals[0])["A"]
vals = [{ "A" => "x" }, Dir, Fiber, Set]
p Headers.new(vals[0])["A"], Headers.new(vals[0]).get("A")

# the maker still answers where the value is the class
def pick(i) = [Page, 5][i]
v = pick(0)[3, 4]
p v.class, v
class Made
  # @rbs return: String
  def ok
    begin
      pick(0)[3, 4]
    rescue NoMethodError
      "rescued"
    else
      "ok"
    end
  end
end
p Made.new.ok

# the other places a method's value comes from
class Branches
  # @rbs env: untyped
  def initialize(env)
    @env = env
  end

  # @rbs key: untyped
  # @rbs return: String?
  def by_case(key)
    case key
    when 0 then @env[0]
    else @env[1]
    end
  end

  # @rbs key: untyped
  # @rbs return: String?
  def by_in(key)
    case key
    in Integer then @env[key]
    in String then key
    end
  end

  # @rbs key: untyped
  # @rbs return: String?
  def by_rescue(key)
    raise ArgumentError if key == 1
    "kept"
  rescue ArgumentError
    @env[key]
  end

  # @rbs key: untyped
  # @rbs return: String?
  def by_and(key)
    key && @env[key]
  end
end
vals = [["y", "z"], Page]
b = Branches.new(vals[0])
p b.by_case(0), b.by_case(5), b.by_in(1), b.by_in("s"), b.by_rescue(0), b.by_rescue(1), b.by_and(1), b.by_and(nil)

# (`void` declares no kind of value)
class Quiet
  # @rbs return: void
  def made
    pick(0)[3, 4]
  end
end
Quiet.new.made
puts "made"

# (a lambda's `return` is not the method's)
class Held
  # @rbs return: String
  def ok
    f = -> { return pick(0)[3, 4] }
    f.call.class.name
  end
end
p Held.new.ok

# (a class of the program's own below no builtin is no maker's answer either)
class Client
  # @rbs options: untyped
  # @rbs return: Client
  def self.of(options)
    options[:client] || Client.new
  end
end
kept = Client.new
many = [{ client: kept }, {}, "uvw", 5, :s, 1.5, nil, Dir, Page, [1], 1..2, Client]
p Client.of(many[0]).equal?(kept), Client.of(many[1]).equal?(kept)
