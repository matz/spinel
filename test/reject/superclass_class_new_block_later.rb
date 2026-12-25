# A superclass written as Class.new in the header, whose block reads a
# constant defined after the header.
class Base
end

class S < Class.new(Base) { p Later }
end

Later = 9
p S.new
