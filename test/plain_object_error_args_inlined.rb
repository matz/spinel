# A method inlined at several calls: each copy's NoMethodError carries its arguments
def got
  yield
rescue NoMethodError => e
  [e.message, e.name, e.args, e.receiver.class]
end
O = Object.new
def next_add(a) = a.map { |v| x = (v == 1 ? (next yield(v)) : O); x + 1 }
def next_push(a) = a.map { |v| x = (v == 1 ? (next yield(v)) : O); x << [v] }
def next_first(a) = a.map { |v| x = (v == 1 ? (next yield(v)) : O); x.first(2) }
def next_mul(a) = a.map { |v| x = (v == 1 ? (next yield(v)) : nil); x * 3 }
p got { next_add([1, 2]) { |v| v } }, got { next_add([1, 2]) { "s" } }, got { next_add([1, 2]) { :s } }
p got { next_push([1, 2]) { |v| v } }, got { next_push([1, 2]) { "s" } }, got { next_push([1, 2]) { :s } }
p got { next_first([1, 2]) { |v| v } }, got { next_first([1, 2]) { "s" } }, got { next_first([1, 2]) { :s } }
p got { next_mul([1, 2]) { |v| v } }, got { next_mul([1, 2]) { "s" } }, got { next_mul([1, 2]) { :s } }
