# Kernel#readlines reads the rest of ARGF's lines, as ARGF.readlines does,
# under the separator, limit and chomp: it is given, in a method as at the
# top level and written as Kernel.readlines. It compiled, then raised
# NameError at run time; with arguments it did not compile.
def rest = readlines("a", 3, chomp: true)
begin
  readlines(nil, 0)
rescue ArgumentError => e
  p e.message
end
p gets
p rest
p readlines
p readlines(chomp: true)
p Kernel.readlines
