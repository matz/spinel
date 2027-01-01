require_relative "internstr"

text = +"grün"
key = InternStr.intern(text)
text << "!"
GC.start
p text, key, key.frozen?, key.equal?(InternStr.intern("grün"))
p key.equal?(-"grün")
p InternStr.same("a\0b", "a\0b".dup)
p InternStr.same("a\0b", "a\0c")
p InternStr.same("text", "text".b)
p InternStr.intern("\xff".b).encoding.name
frozen = "stay".freeze
p frozen.equal?(InternStr.intern(frozen))
p InternStr.same("", "".dup)
