module M; def self.s = 0; end
def m = [M.respond_to?(:s), M.singleton_methods.include?(:s), M.respond_to?(:s, true)]
p m
class << M
  private :s
end
p m
module N; def self.t = 0; end
def n = N.respond_to?(:t)
p n
N.private_class_method :t
p n
N.public_class_method :t
p n
