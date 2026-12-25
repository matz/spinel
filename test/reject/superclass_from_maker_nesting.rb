# A superclass that the header builds. Its block asks for the scopes it is
# written in.
class Base; end
class S < Class.new(Base) { def n = Module.nesting }; end
p S.new.n
