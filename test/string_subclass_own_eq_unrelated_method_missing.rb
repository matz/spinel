# A method_missing of a program class gives no builtin a to_str, so a boxed
# match of builtin elements compares by String#=== and finds no match.
class SS < String; def ==(o) = true; end
class Logger2; def method_missing(n, *a) = super; end
s = SS.new("z")
p [1, :a, nil].any?(s)
