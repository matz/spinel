# A path header `module M::A` over a constant M's body may have assigned a
# String under a condition: CRuby says "A is not a module" where the write
# has run, and the program is refused as a bare header's is.
# spinel: reject-constant-kind
module M
  if ARGV.empty? then A = "Module" end
end
module M::A; end
puts "no raise"
