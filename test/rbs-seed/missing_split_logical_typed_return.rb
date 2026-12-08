# A call no method of the seeded class answers, where a subclass has a
# method_missing, is split into a class test over method_missing and the
# NoMethodError (`r.instance_of?(K) ? r.method_missing(:[], k) : r[k]`).
# An `||` or `&&` of two such splits has no type of its own; beside the
# object in a ternary its value is held boxed, and the seeded object
# return takes it unboxed.
class MslGadget; end

class MslGhost < MslGadget
  def method_missing(name, *args)
    raise NoMethodError, "ghost has no #{name}"
  end

  def respond_to_missing?(name, include_private = false) = false
end

class MslWidget
  def initialize(value)
    @value = value
  end

  def either(key, force = false)
    (force || @value.is_a?(Hash)) ? (@value[key] || @value["*"]) : @value
  end

  def both(key, force = false)
    (force || @value.is_a?(Hash)) ? (@value[key] && @value["*"]) : @value
  end
end

[MslGadget.new, MslGhost.new].each do |g|
  w = MslWidget.new(g)
  p w.either("a").class
  p w.both("a").class
  %i[either both].each do |m|
    begin
      w.send(m, "a", true)
      puts "#{m}: no raise"
    rescue NoMethodError => e
      puts "#{m}: #{e.message}"
    end
  end
end
