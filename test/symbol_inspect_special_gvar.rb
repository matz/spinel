# A Symbol naming a special global prints bare, as CRuby's symbol name rule
# reads it: one punctuation byte, $- and one identifier character, and a
# numbered match group.
p :$!, :$~, :$0, :$*, :$$, :$?, :$@, :$/, :$\, :$;, :$,, :$., :$=, :$:, :$<, :$>, :$", :$&, :$`, :$', :$+
p :$-w, :$-0, :$1, :$12, :$stdout, :$_x
p :"$!".inspect, :"$!!", :"$-", :"$-ww", :"$01", :"$1a", :"$"
p({ :$! => 1 })
