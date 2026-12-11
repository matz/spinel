# spinel: reject-unsupported: unsupported eval of a runtime string
# ... where the String's text around its interpolations does not parse on its own:
# "::#{n}" reads as `::x`, whose recovered constant path has no name. The parse-side
# name walk took that missing name to Prism's constant pool and aborted the compiler.
def lookup(n) = eval("::#{n}")
p lookup("String")
