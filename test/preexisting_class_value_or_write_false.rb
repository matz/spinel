class A; class << self; attr_accessor :count; end; end
class C; class << self; attr_accessor :count; end; end
k = [A, C][1]
p(k.count ||= false)
p C.count
