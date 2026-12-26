# A path header `module M::A` over a constant M's body may have assigned a
# String under a condition: CRuby says "A is not a module" where the write
# has run. Here the program reads the constant too, which may be the String
# or the module, and is refused as a bare header's is.
# spinel: reject-constant-kind
module M
  if ARGV.empty? then A = "Module" end
end
module M::A; end
p M::A
