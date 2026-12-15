class Object
  def try_bang(*a, &b) = __send__(*a, &b)
end

class Tool
  def collect_concat = [:tool, 2]
  def detect = :tool_detect
end

def find_all_of(o, &b) = o.find_all(&b)

p Tool.new.try_bang(:collect_concat) { |x| x }
p [1, 2].try_bang(:collect_concat) { |x| [x, x] }
p({a: 1}.try_bang(:collect_concat) { |k, v| [k, v] })
p Tool.new.try_bang(:detect) { |x| x }
p [4, 5].try_bang(:detect) { |x| x > 4 }
p({a: 1}.try_bang(:find_all) { |k, v| true })
p [1, 2].try_bang(:find_all) { |v| v > 1 }
p find_all_of({a: 1, b: 2}) { |k, v| v > 1 }
p find_all_of([1, 2, 3]) { |v| v > 1 }
p find_all_of(1..4) { |v| v.even? }
