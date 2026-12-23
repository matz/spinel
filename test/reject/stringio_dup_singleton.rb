# dup and clone of a StringIO that has singleton methods would build the
# copy from the native part alone, where CRuby's dup drops the singleton
# methods and its clone keeps them: refused
require "stringio"

io = StringIO.new(+"abc")
def io.hi = 1
p io.dup.respond_to?(:hi)
p io.clone(freeze: true).frozen?
