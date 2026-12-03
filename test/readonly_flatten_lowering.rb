# Regression test for NodeTable-side sym-proc (&:name), Hash/Array subclass
# forwarding super, and read-only parenthesized pattern flattening.

class SymProcBox
  attr_reader :v
  def initialize(v)
    @v = v
  end
  def double
    @v * 2
  end
  def -@
    -@v
  end
  def +@
    +@v
  end
  def ~
    ~@v
  end
  class_eval <<~RUBY
    def self.eval_doubles(arr)
      arr.map(&:double)
    end
  RUBY
end

boxes = [SymProcBox.new(2), SymProcBox.new(5)]
p boxes.map(&:double)
p boxes.map(&(:double))
p boxes.map(&:"double")
p boxes.map(&:double.to_proc)
p boxes.map(&:-@)
p boxes.map(&:+@)
p boxes.map(&:~)
p SymProcBox.eval_doubles(boxes)

# Dynamic dispatch via &:send / &:public_send (exercises pre-lowering name tracking)
class DynTarget
  def greet
    "hi"
  end
end
p [:greet].map { |m| [DynTarget.new].map { |t| t.public_send(m) } }.flatten
p [DynTarget.new].map(&:greet)

# Hash and Array subclasses with def m(...); super; end (direct and class_eval)
class SubHash < Hash
  def fetch(...)
    super
  end
  class_eval <<~RUBY
    def [](...)
      super
    end
  RUBY
end

h = SubHash.new
h[:a] = 10
p h.fetch(:a)
p h.fetch(:missing, 99)
p h[:a]

class SubArray < Array
  def fetch(i, ...)
    i = i.to_i
    super
  end
  class_eval <<~RUBY
    def first(...)
      super
    end
  RUBY
end

a = SubArray.new([1, 2, 3, 4])
p a.fetch("1")
p a.fetch(9, :none)
p a.first(2)

# Read-only parenthesized patterns (case/in, =>, in, alternation, hash, find, pin, guard)
def match_cases(val)
  case val
  in [(Integer => x), (Integer => y)] if (x + y) == 7
    [:pair, x, y]
  in [*, (String => s), *] if s.length > 2
    [:found, s]
  in { k: (1 | 2 => n) }
    [:hash, n]
  in (^(3 + 4))
    [:pinned]
  else
    [:other]
  end
end

p match_cases([3, 4])
p match_cases([1, "abc", 2])
p match_cases({ k: 2 })
p match_cases(7)
p match_cases([1, 2])

[10, 20] => [(Integer => p1), (Integer => p2)]
p [p1, p2]
p ([1, 2] in [(1 | 2), (2 | 3)])
