# push, append and unshift with a splat spread its elements when the call
# also passes a `&` block argument held in a boxed local or a Proc local.
class Conv
  def to_proc
    puts "to_proc"
    proc { |v| v }
  end
end

class Hold
  attr_reader :a

  def set = @a = [1, "a"]
end

def make_proc
  puts "make_proc"
  proc { |v| v }
end

t = [7, "b"]
b_nil = [nil, 3][0]
b_proc = [proc { |v| v }, 3][0]
b_sym = [:to_s, 3][0]
b_obj = [Conv.new, 3][0]
b_int = [nil, 3][1]

x = [1, "a"]
p x.push(*t, &b_nil)
p x.push(*t, &b_proc)
p x.append(*t, &b_sym)
p x.unshift(*t, &b_obj)
p x.push(0, *t, &make_proc)
p x.push(*t, &Conv.new)

y = [1, 2]
p y.push(*[5, 6], &b_proc)

begin
  x.push(*t, &b_int)
rescue TypeError => e
  puts e.message
end
p x.size

[true, false].each do |s|
  h = Hold.new
  h.set if s
  z = h.a
  begin
    p z.push(*t, &b_proc)
  rescue NoMethodError => e
    puts e.message
  end
end
