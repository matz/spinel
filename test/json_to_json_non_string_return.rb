# Direct calls to a program object's to_json with arguments or a splat
# return the method's value directly.

require "json"

class X
  def to_json(*a) = a
end

class Y
  def to_json(*a, **k) = [a, k]
end

class Z
  def to_json(st = nil) = 42
end

class W
  def raw(*a) = a
  alias to_json raw
end

p [:x_noarg, X.new.to_json]
p [:x_arg, X.new.to_json(3)]
p [:x_splat, X.new.to_json(1, *[2])]
p [:x_only_splat, X.new.to_json(*[4, 5])]
p [:y_kw, Y.new.to_json(flag: 9)]
p [:y_splat_kw, Y.new.to_json(1, *[2], flag: true)]
p [:z_noarg, Z.new.to_json]
p [:z_arg, Z.new.to_json(1)]
p [:w_splat, W.new.to_json(1, *[2])]

arr = [X.new, { a: 1 }]
p [:boxed_x, arr[0].to_json(3)]
p [:boxed_h, arr[1].to_json({})]

p [:gen_err, (begin; JSON.generate(X.new); rescue TypeError => e; [e.class, e.message]; end)]
