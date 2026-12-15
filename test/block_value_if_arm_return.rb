# A return, a next or a redo as one arm of an `if` whose value the block
# hands on: the arm is the statement it is, and the other arm is the value.

# each on a receiver of more than one class, as the method's last statement
def pick(c)
  c.each do |e|
    if e.is_a?(Symbol)
      p e
    else
      return e
    end
  end
end
p pick(["d"]), pick([:x, "y"]), pick({ a: 1 }), pick([:only])

# The return in the first arm
def first_sym(c)
  c.each do |e|
    if e.is_a?(Symbol)
      return e
    else
      p e
    end
  end
end
p first_sym(["d", :x]), first_sym({ a: 1 })

# The ternary, and the each's value used
def tern(c)
  r = c.each do |e|
    e.is_a?(Symbol) ? p(e) : (return e)
  end
  r
end
p tern(["d"]), tern([:x]).size, tern({ a: 1 })

# map: the block's value is the element
def mapped(c)
  c.map do |e|
    if e.is_a?(Symbol)
      e
    else
      return e
    end
  end
end
p mapped(["d"]), mapped([:x, :y])

# A nested if, a return with no value and with two
def nested(c)
  c.map do |e|
    if e.is_a?(Symbol)
      if e == :stop
        return
      else
        e
      end
    else
      return e, 1
    end
  end
end
p nested([:a, :b]), nested([:a, :stop]), nested([:a, "s"])

# next and redo in an arm
def nexts(c)
  c.map do |e|
    if e.is_a?(Symbol)
      next :sym
    else
      e
    end
  end
end
p nexts([:a, 1, "s"]), nexts({ a: 1 })

def redos(c)
  tries = 0
  c.map do |e|
    tries += 1
    if e.is_a?(Symbol) && tries < 3
      redo
    else
      [e, tries]
    end
  end
end
p redos([:a, 1])

# The if as an argument
def show(x) = x
def arg(c)
  c.map do |e|
    show(e.is_a?(Symbol) ? (return e) : e)
  end
end
p arg([1, "s"]), arg([1, :y, 2])

# In a lambda the return answers the lambda
l = lambda do |c|
  c.map do |e|
    if e.is_a?(Symbol)
      return [:lambda, e]
    else
      e
    end
  end
end
p l.call([1, 2]), l.call([1, :z])

# I18n.translate's shape: the candidates of a default out of a keyword rest
def translate(key = nil, throw: false, raise: false, locale: nil, **options)
  default = options.delete(:default)
  result = key == :a ? "A" : nil
  return result unless result.nil?
  candidates = default.is_a?(Array) ? default : [default]
  candidates.each do |candidate|
    if candidate.is_a?(Symbol)
      return result unless result.nil?
    else
      return [candidate, options.size]
    end
  end
end
p translate(:a), translate(:b, default: "d"), translate(:b, default: [:x, "y"], n: 1)
