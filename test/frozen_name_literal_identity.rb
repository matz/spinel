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
