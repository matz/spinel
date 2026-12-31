# A boxed receiver whose class defines the name later: the call before that def runs the top-level method.
def depth = 7
class A
end
class Other
  def depth = 8
end
x = [A.new, Other.new]
x.each { |o| p o.send(:depth) }
x.each { |o| p o.method(:depth).call }
class A
  def depth = 9
end
x.each { |o| p o.send(:depth) }
x.each { |o| p o.method(:depth).call }
x.each { |o| p o.depth }

# the same with an argument
def deep(n) = n + 7
class A2
end
class Other2
  def deep(n) = n + 8
end
x = [A2.new, Other2.new]
x.each { |o| p o.send(:deep, 1) }
x.each { |o| p o.method(:deep).call(1) }
class A2
  def deep(n) = n + 9
end
x.each { |o| p o.send(:deep, 1) }
x.each { |o| p o.method(:deep).call(1) }
x.each { |o| p o.deep(1) }
