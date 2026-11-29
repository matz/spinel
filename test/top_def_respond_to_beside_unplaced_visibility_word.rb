# respond_to? of a top-level def that reads its self, beside a visibility
# word naming it that only a method body holds: the respond_to? is answered
# (the probe the compiler makes for it runs nothing), and main's own call
# runs the def.
def hide = private(:mw)
public def mw(x) = [:mw, self.class, x]
p 5.respond_to?(:mw), "s".respond_to?(:mw)
p mw(1)
