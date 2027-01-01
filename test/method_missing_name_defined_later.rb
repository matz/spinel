# A class that hands the names it lacks on by method_missing hands on those of its own methods too, where they are made
# later or removed.
class Target
  def word = :target
  def add(a, b = 1) = a + b
  def pair
    yield 1
    yield 2
  end
end
class Proxy
  def initialize = @target = Target.new
  def method_missing(name, *args, &block) = @target.__send__(name, *args, &block)
  def respond_to_missing?(*) = true
  def go = word
end

p Proxy.new.go, Proxy.new.word, Proxy.new.add(3), Proxy.new.add(3, 4)
Proxy.new.pair { |x| p x }

class Proxy
  def word = :proxy
  def add(a, b = 0) = [a, b]
  def pair = yield(9)
end
p Proxy.new.go, Proxy.new.word, Proxy.new.add(3), Proxy.new.add(3, 4)
Proxy.new.pair { |x| p x }

class Proxy
  remove_method :word
end
p Proxy.new.go

# in its own body, before the def; the splat holds no argument
class Early
  def initialize = @target = Target.new
  def method_missing(name, *args) = @target.__send__(name, *args)
  ruby2_keywords(:method_missing) if respond_to?(:ruby2_keywords, true)
  def respond_to_missing?(*) = true
  def go = word
  p new.go
  def word = :early
end
p Early.new.go
