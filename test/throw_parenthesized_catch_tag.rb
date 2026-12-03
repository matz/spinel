# throw with the tag an argumentless catch hands its block, written in
# parentheses: `(o)`, `((o))` and a statement list ending in it, `(f; o)`,
# are the same tag, as `o` is. The statements before it run first.

def f(x) = (puts "f #{x}"; x)

p(catch { |o| throw (o), :paren })
p(catch { |o| throw ((o)), :nested })
p(catch { |o| throw (f(1); o), :seq })
p(catch { |o| throw (f(2); (f(3); o)), :seq_nested })
p(catch { |o| throw (o) })

# the tag also passed on to a catch of its own
p(catch { |o| catch((o)) { throw o, :inner }; :after })
p(catch { |o| catch((f(4); o)) { throw (o), :inner2 } })

# a String tag of its own, and a Symbol, in parentheses
s = +"tag"
p(catch(s) { throw (s), :string })
p(catch(s) { throw (f(5); s), :string_seq })
p(catch(:sym) { |o| throw (o), :symbol })

# a copy of the tag is not the tag
r = catch { |o| catch { throw (o.dup), :copy } rescue p $!.class; :not_caught }
p r
