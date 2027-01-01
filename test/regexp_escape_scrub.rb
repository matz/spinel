# Escaping checks the source coderange before scrub sees its replacement.
text = ["c3a9"].pack("H*").force_encoding("UTF-8")
Regexp.escape(text)
p text.scrub("\x80").bytes
