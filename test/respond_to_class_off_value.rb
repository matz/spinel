# respond_to? on a class read off a class value (`k::Inner`) answers as that
# class does, for its own class methods too, also one that nothing calls.
class Outer
  class Inner
    def self.go(n) = n
    def self.hidden = 1
    private_class_method :hidden
    def inst = 1
  end
  Same = Inner
  Maybe = Inner if ARGV.empty?
end

class Left
  class Part
    def self.left = 1
  end
end

class Right
  class Part
    def self.only = 1
  end
end

def pick(i)
  puts "pick #{i}"
  [Left, Right, nil][i]
end

k = Outer
p k::Inner.respond_to?(:go)
p k::Inner.respond_to?("go")
p k::Inner.respond_to?(:nope)
p k::Inner.respond_to?(:inst)
p [k::Inner.respond_to?(:hidden), k::Inner.respond_to?(:hidden, true)]
p k::Inner.respond_to?(:puts, true)
p k::Inner&.respond_to?(:go)
p k::Inner.send(:respond_to?, :go)
p k::Same.respond_to?(:go)
p k::Maybe.respond_to?(:go)
p(k::Inner.respond_to?(:go) ? 1 : 0)

# the class the run picks answers
p pick(0)::Part.respond_to?(:left)
p pick(1)::Part.respond_to?(:left)
p pick(1)::Part.respond_to?(:only)
p [Left, Right].map { |o| o::Part.respond_to?(:only) }
begin
  pick(2)::Part.respond_to?(:left)
rescue TypeError => e
  puts e.message
end
