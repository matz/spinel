module Q1; def self.setup = (def j(a, &b) = [:q1, a, b&.call, super]); end
class K; def j(a) = [:k, a]; end
class K; prepend Q1; end
o = K.new
Q1.setup
p o.j(3) { :blk }
p o.respond_to?(:j)
