# The same bytes can name a class (US-ASCII) and a UTF-8 literal.
# All name readers must agree, even when the first request is boxed.
class Label; end
def name_of(x) = x.name
name = name_of(Label)
p name.equal?("Label")
p name.equal?(Label.name)
p name.equal?(:Label.name)
p name.equal?(name_of(:Label))
p (-name).equal?(name)
p name_of(Encoding::UTF_8).equal?("UTF-8")
GC.start
p (-(+"Label")).equal?("Label")
p Label.name.equal?(name)

# Non-ASCII names and literals both use UTF-8.
class École; end
p École.name.equal?("École")
p École.name.equal?(:École.name)

# Encoding survives a mutable copy, even before a local adopts it.
p (-(+name)).equal?(name)
p (-name.dup).equal?(name)
p (-name.clone).equal?(name)
p (-name.clone(freeze: false)).equal?(name)
p (-name.dup).equal?("Label")
p (-name.dup.force_encoding("UTF-8")).equal?("Label")

# Counted spellings use the same table as ordinary names.
p name_of(:"é\0x").equal?("é\0x")
p :"é\0x".name.equal?("é\0x")
p name_of(:"a\0x").equal?("a\0x")
p :"a\0x".name.bytesize
