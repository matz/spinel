# A method that requires a computed name may be called by a name made at run time (`v.public_send(reader)`), here in a
# method an `inherited` hook calls. The hook runs no earlier than the statement that defines it, so the files required
# before keep their places, and `include Reqs` its `included` hook: `base.extend(ClassMethods)` was refused.
def install(*names) = names.reject { |n| require n; true }
require_relative "computed_require_name_made_in_callback/v"

class W < V
  req a: 1
end

class X < W
  req b: 2
end

p V.reqs, W.reqs, X.reqs
X.each_req([W, X], :reqs) { |v, n, x| p [v, n, x] }
p W.new.a(0)
