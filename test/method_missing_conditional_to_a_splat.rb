# `*obj` asks a method_missing for to_a where it, or respond_to_missing?, is
# defined under a condition, and takes the object itself where neither ran.
class Both
  if ARGV.empty?
    def method_missing(name, *args) = name == :to_a ? [1, 2] : super
    def respond_to_missing?(name, priv = false) = name == :to_a
  end
end

class HookOnly
  if ARGV.empty?
    def method_missing(name, *args) = name == :to_a ? [3, 4] : super
  end
  def respond_to_missing?(name, priv = false) = name == :to_a
end

class AskOnly
  def method_missing(name, *args) = name == :to_a ? [5, 6] : super
  unless ARGV.size > 0
    def respond_to_missing?(name, priv = false) = name == :to_a
  end
end

class Skipped
  if ARGV.size > 0
    def method_missing(name, *args) = [0]
    def respond_to_missing?(name, priv = false) = true
  end
end

class Refuses
  if ARGV.empty?
    def respond_to_missing?(name, priv = false) = false
  end
  def method_missing(name, *args) = [0]
end

class Answers
  def initialize(v) = @v = v
  if ARGV.empty?
    def method_missing(name, *args) = name == :to_a ? @v : super
    def respond_to_missing?(name, priv = false) = name == :to_a
  end
end

def rest(*list) = list
def two(a, b) = [b, a]

p [*Both.new], [0, *HookOnly.new, 9], [*AskOnly.new]
p rest(*Both.new), rest(7, *AskOnly.new), two(*HookOnly.new)
a, *b = *Both.new
p a, b
p [*Skipped.new].map(&:class), rest(*Skipped.new).size, [*Refuses.new].map(&:class)

nothing = Answers.new(nil)
p [*nothing] == [nothing]
begin
  p [*Answers.new(3)]
rescue TypeError => e
  puts e.message
end

made = 0
make = -> { made += 1; Both.new }
p [*make.call], made
