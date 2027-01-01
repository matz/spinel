# `**obj` asks a method_missing for to_hash, whatever its body looks like and
# where it is defined under a condition.
class Cased
  def method_missing(name, *args)
    case name
    when :to_hash then { k: 1, j: 2 }
    else super
    end
  end

  def respond_to_missing?(name, priv = false) = name == :to_hash || super
end

class Conditional
  if ARGV.empty?
    def method_missing(name, *args) = name == :to_hash ? { k: 3 } : super
    def respond_to_missing?(name, priv = false) = name == :to_hash
  end
end

class Skipped
  if ARGV.size > 0
    def method_missing(name, *args) = { k: 0 }
    def respond_to_missing?(name, priv = false) = true
  end
end

class Wrong
  def method_missing(name, *args) = 5
  def respond_to_missing?(name, priv = false) = name == :to_hash
end

class Taker
  attr_reader :k
  def initialize(k:) = @k = k
end

def rest(**opts) = opts
def named(k:, j: 0) = [k, j]

p rest(**Cased.new), rest(z: 0, **Conditional.new), named(**Cased.new)
p({ a: 1, **Conditional.new })
p Taker.new(**Conditional.new).k
p ->(k:) { k }.call(**Conditional.new)

begin
  rest(**Skipped.new)
rescue TypeError => e
  puts e.message
end
begin
  rest(**Wrong.new)
rescue TypeError => e
  puts e.message
end

made = 0
make = -> { made += 1; Conditional.new }
p rest(**make.call), made

# one that declines to_hash raises for named keywords too, and is not read as no keywords
def optional(k: 99) = k

begin
  p optional(**Skipped.new)
rescue TypeError => e
  puts e.message
end
begin
  p named(**Skipped.new)
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
p optional(**Conditional.new)
