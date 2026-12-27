# spinel: not-cruby -- a builtin top-level constant the program never names, asked by const_get with a name made at run time, raises NotImplementedError naming it; CRuby answers the constant.
# A name no builtin and no class of the program has keeps CRuby's NameError,
# and one the program writes is found.
class Known; end
def ask(recv, *parts)
  p recv.const_get(parts.join)
rescue NotImplementedError, NameError => e
  puts "#{e.class}: #{e.message}"
end
ask(Object, "Str", "ing")
ask(Object, "Compar", "able")
ask(Object, "No", "Such")
ask(Object, "Kno", "wn")
k = Object
k = nil if ARGV.size > 99
ask(k, "Struc", "t")
