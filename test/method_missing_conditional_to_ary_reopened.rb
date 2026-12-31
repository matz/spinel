# A class reopened with its hooks under a condition whose branch does not run
# keeps the conversion that an earlier method_missing answers.
class Direct
  def method_missing(name, *args) = name == :to_ary ? [1, 2] : super
  def respond_to_missing?(name, priv = false) = name == :to_ary
end

class Direct
  if ARGV.size > 0
    def method_missing(name, *args) = name == :to_ary ? [8, 9] : super
    def respond_to_missing?(name, priv = false) = name == :to_ary || super
  end
end

class Up
  def method_missing(name, *args) = name == :to_ary ? [3, 4] : super
  def respond_to_missing?(name, priv = false) = name == :to_ary || super
end

class Under < Up
end

class Under
  if ARGV.size > 0
    def method_missing(name, *args) = super
    def respond_to_missing?(name, priv = false) = super
  end
end

class Named
  def method_missing(name, *args) = name == :to_ary ? [6, 7] : super
  def respond_to_missing?(name, priv = false) = name == :to_ary || super
end

Also = Named
class Also
  if ARGV.size > 0
    def method_missing(name, *args) = super
    def respond_to_missing?(name, priv = false) = super
  end
end

[Direct, Under, Named].each do |k|
  a, b = k.new
  p a, b
  p [k.new, 5].flatten
end
