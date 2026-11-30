# ARGF.read keeps a NUL byte and the bytes after it, in a line and across
# lines and in the last line without a newline
s = ARGF.read
p s.bytesize
p s.bytes
p s.count("\0")
