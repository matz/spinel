require_relative "enccopy"
text = +"hé"
binary = "\xff".b
p EncCopy.copy(text, binary).equal?(text)
p [text.bytes, text.encoding.name, binary.encoding.name]
p EncCopy.copy(binary, "abc").equal?(binary)
p [binary.bytes, binary.encoding.name, binary.valid_encoding?]
def attempt(dst, src)
  p EncCopy.copy(dst, src)
rescue StandardError => e
  p [e.class, e.message]
end
attempt("x".freeze, "a".b)
attempt("x".freeze, "a")
p EncCopy.copy("dest".dup, "abc".dup.force_encoding("US-ASCII")).encoding.name
