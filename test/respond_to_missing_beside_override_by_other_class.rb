# respond_to_missing? is asked for a class that has no respond_to? of its own,
# also when another class of the program overrides respond_to?.
class Opts
  def respond_to_missing?(name, include_private)
    true
  end
end

class Dyn
  def method_missing(name, *args)
    name.to_s.start_with?("get_") ? name.to_s.sub("get_", "") : super
  end

  def respond_to_missing?(name, include_private = false)
    name.to_s.start_with?("get_") || super
  end
end

class Other
  def respond_to?(name, include_private = false)
    super
  end
end

class Both
  def respond_to?(name, include_private = false)
    name == :forced || super
  end

  def respond_to_missing?(name, include_private = false)
    name.to_s.end_with?("?")
  end
end

class Hash2 < Hash
  def respond_to_missing?(name, include_private = false)
    name.to_s.end_with?("!") || super
  end
end

p Opts.new.respond_to?(:blah)
p Other.new.respond_to?(:blah)
d = Dyn.new
p d.respond_to?(:get_x), d.respond_to?(:other)
p d.get_x
p Both.new.respond_to?(:forced), Both.new.respond_to?(:ok?), Both.new.respond_to?(:nope)
p Hash2.new.respond_to?(:go!), Hash2.new.respond_to?(:go)
p Hash2.new.respond_to?(:size)
name = :get_y
p d.respond_to?(name)
