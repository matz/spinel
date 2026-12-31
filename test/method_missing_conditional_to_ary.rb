# An object whose method_missing answers to_ary is converted where the hook, or
# respond_to_missing?, is defined under a condition, once that branch has run.
class Both
  if ARGV.empty?
    def method_missing(name, *args) = name == :to_ary ? [1, 2] : super
    def respond_to_missing?(name, priv = false) = name == :to_ary
  end

  def open_method = :open
end

class HookOnly
  if ARGV.empty?
    def method_missing(name, *args) = name == :to_ary ? [3, 4] : super
  end
  def respond_to_missing?(name, priv = false) = name == :to_ary
end

class AskOnly
  def method_missing(name, *args) = name == :to_ary ? [5, 6] : super
  unless ARGV.size > 0
    def respond_to_missing?(name, priv = false) = name == :to_ary
  end
end

class Other
  if ARGV.size > 0
    def method_missing(name, *args) = [0, 0]
  else
    def method_missing(name, *args) = [7, 8]
  end
  def respond_to_missing?(name, priv = false) = true
end

class Skipped
  if ARGV.size > 0
    def method_missing(name, *args) = [0, 0]
  end
  def respond_to_missing?(name, priv = false) = true
end

class Up
  def method_missing(name, *args) = name == :to_ary ? [9, 10] : super
  def respond_to_missing?(name, priv = false) = name == :to_ary
end

class Under < Up
  if ARGV.size > 0
    def method_missing(name, *args) = [0, 0]
    def respond_to_missing?(name, priv = false) = true
  end
end

[Both, HookOnly, AskOnly, Other, Under].each do |k|
  a, b = k.new
  p a, b
end
a, b = Skipped.new
p a.class, b

p [Both.new, 3].flatten
[Both.new].each { |x, y| p x, y }
p [[Both.new, 3], 4].join("-")

# The methods after the branch stay public.
p Both.new.open_method
