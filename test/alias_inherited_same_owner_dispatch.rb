# A subclass's alias of an inherited method the run may not define overrides
# another method of the same class: a call on the parent's type dispatches to
# it, though one class defines both methods.
if ARGV.empty?
  class AisoBase
    def react(a) = "react #{a}"
    def deny(a, b = 2) = "deny #{a} #{b}"
    def count = "none"
    def size = 42
    def each = yield(:one)
    def each_twice
      yield 1
      yield 2
    end
    def go = react(0)
  end
end

class AisoJson < AisoBase
  alias react deny
  alias count size
  alias each each_twice
end

class AisoOther < AisoBase; end

def aiso_make(on) = on ? AisoJson.new : AisoOther.new

json = aiso_make(ARGV.empty?)
other = aiso_make(false)
puts json.react(1), other.react(1)
puts json.react(1, 3)
begin
  other.react(1, 3)
rescue ArgumentError => e
  puts e.message
end
p json.count, other.count
json.each { |x| p x }
other.each { |x| p x }
puts json.go, other.go
