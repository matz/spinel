# --emit-rbs writes an anonymous Struct's instance as untyped: the class has
# no name, so no RBS type names it.
def mk = Struct.new(:w).new(1)
p mk.w
