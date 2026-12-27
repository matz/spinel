# `K[i] op= v` on a class that lacks [] or []= calls the one it has and raises
# NoMethodError for the other
class Plain; end
module Space; end
class Getter
  def self.[](i) = i
end
class Empty
  def self.[](i) = nil
end
class Setter
  def self.[]=(i, v)
    p [:set, i, v]
  end
end
class Base
  def self.[](i) = 3
  def self.[]=(i, v)
    p [i, v]
  end
end
class Sub < Base; end
Row = Struct.new(:a)
Own = Struct.new(:a) do
  def self.[]=(i, v)
    p [:own, i, v]
  end
end

def try
  yield
rescue NoMethodError => e
  puts e.message
end

try { Plain[1] += 1 }
try { Plain[1] ||= 1 }
try { Plain[1] &&= 1 }
try { Space[1] += 1 }
try { Getter[1] += 1 }
p(Getter[1] ||= 5)
try { Empty[1] ||= 5 }
try { Setter[1] &&= 5 }
Sub[1] += 1

# a Struct's [] makes a record, and its constant is no container
try { Row[1] = [2] }
Row[1] ||= [2]
try { Row[1] &&= [2] }
Own[1] = 2
Own[1] &&= 3
p Row.new(4), Own.new(5)
