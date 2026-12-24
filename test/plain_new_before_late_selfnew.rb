class C; def initialize(x = 0) = @x = x; end
p C.new(1).class
class C; def self.new(*a) = :custom; end
p C.new(1)
