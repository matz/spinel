class SparseCalls
  def value = 7
  def first = value + 1
end

obj = SparseCalls.new
p obj.first
body = (0...180).map { |i| "def f#{i}(x); x + value + #{i}; end" }.join("\n")
SparseCalls.class_eval(body, "generated.rb", 1)
p obj.f179(1), obj.f73(2), obj.f0(3)
class SparseCalls
  def value = 42
end
GC.start
p obj.first, obj.f179(1), obj.f73(2), obj.f0(3)
p obj.method(:f73).source_location
