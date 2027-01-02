# Array() of a MatchData: its to_ary, its to_a, else the MatchData in an Array.
def show(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

M = "xab".match(/(a)(b)?/)
show("match") { Array(M) }
show("a group with no match") { Kernel.Array("xa".match(/(a)(b)?/)) }
show("map") { [M, nil, 1].map { Array(_1) } }
list = Array(M)
list << 1
show("a new Array") { [list, Array(M)] }

one = "xa".match(/a/)
def one.to_a = [:singleton]
show("singleton") { Array(one) }

module Lead
  def to_a = [:lead, super.size]
end
class MatchData
  prepend Lead
end
show("prepended") { Array(M) }

class MatchData
  def to_ary = [:to_ary]
end
show("to_ary") { Array(M) }
class MatchData
  def to_ary = 7
end
show("to_ary of another class") { Array(M) }
class MatchData
  def to_ary = nil
end
module Lead
  def to_a = nil
end
show("nil from both") { Array(M).map(&:class) }
module Lead
  def to_a = 5
end
show("to_a of another class") { Array(M) }

class MatchData
  undef_method :to_ary
  def respond_to?(name, all = false)
    puts "respond_to? #{name}"
    name == :to_ary
  end
end
show("respond_to? of the program") { Array(M).map(&:class) }

# a to_a that is undefined: respond_to_missing? is asked once, and method_missing's answer is checked
Lead.send(:undef_method, :to_a)
class MatchData
  remove_method :respond_to?
  def respond_to_missing?(name, all)
    puts "respond_to_missing? #{name} #{all}"
    name == :to_a && $answers
  end
  def method_missing(name, *) = $value
end
[[false, 7], [true, 7], [true, nil], [true, [1]]].each do |answers, value|
  $answers, $value = answers, value
  show("#{answers} #{value.inspect}") { Array(M).map(&:class) }
end

# a respond_to? that removes or adds the object's own to_a: the method that is there after it counts,
# MatchData's own once the undefinition in Lead is gone
module Lead
  def to_a = nil
  remove_method :to_a
end
class MatchData
  remove_method :respond_to_missing?, :method_missing
end
[[true, :remove_method], [false, :remove_method], [true, :define_method]].each do |answer, change|
  m = "a".match(/a/)
  m.define_singleton_method(:to_a) { ["own"] }
  m.define_singleton_method(:respond_to?) do |name, all = false|
    if name == :to_a
      change == :remove_method ? singleton_class.send(change, :to_a) : define_singleton_method(:to_a) { ["new"] }
    end
    answer
  end
  show("#{answer} #{change}") { Array(m).map { _1.is_a?(String) ? _1 : _1.class } }
end
