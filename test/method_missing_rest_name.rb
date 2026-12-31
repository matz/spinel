# A method_missing that takes the name in its rest, `method_missing(*args)`, and sends `*args` on hands over the names it
# is given, as `method_missing(name, *args)` does: `defaults`, which only its own class calls, is none of them. So nothing
# calls the class method `defaults` when the program runs, whatever the value sent to may be.
class Entry
  def initialize(text)
    @type = text[/[^;]+/].delete(" ")
  end

  def to_str = @type
  def respond_to_missing?(*args) = to_str.respond_to?(*args)

  def method_missing(*args, &block)
    to_str.send(*args, &block)
  end
end

class Base
  attr_reader :options

  def self.defaults(more)
    define_method(:defaults) { super().merge(more) }
  end

  def defaults = { a: 1 }

  def initialize(options = {})
    @options = defaults.merge(options)
  end
end

class First < Base
  defaults b: 2
end

class Second < First
  defaults c: 3
end

env = { "accept" => "text/html; q=1", "length" => 3, "none" => nil }
e = Entry.new(env["accept"])
p e.upcase, e.size, e.sub("html") { |s| s.capitalize }
p First.new.options, Second.new(a: 0).options

# Where the method changes the rest first, or gives it to a method that may, the name sent is another one.
class Target
  def shown(*a) = [:shown, a]
  def hidden(*a) = [:hidden, a]
  def third(*a) = [:third, a]
  def fourth(*a) = [:fourth, a]
end

class Shifted
  def initialize(to) = @to = to
  def respond_to_missing?(*) = true

  def method_missing(*args)
    args.shift
    @to.send(*args)
  end
end

class Handed
  def initialize(to) = @to = to
  def respond_to_missing?(*) = true
  def rename(list) = list[0] = :third

  def method_missing(*args)
    rename(args)
    @to.send(*args)
  end
end

class Bound
  def initialize(to) = @to = to
  def respond_to_missing?(*) = true

  def method_missing(*args)
    binding.local_variable_get(:args)[0] = :fourth
    @to.send(*args)
  end
end

to = [Target.new, 3, nil][ARGV.size]
p Shifted.new(to).shown(:hidden, 1)
p Handed.new(to).shown(1)
p Bound.new(to).shown(1)
