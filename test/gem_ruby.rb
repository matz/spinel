# spinel: not-cruby -- a compiled program has no Ruby installation; CRuby answers its installed ruby path
# Gem.ruby delegates to RbConfig.ruby ("ruby" in a compiled program) and quotes paths containing whitespace.
p Gem.ruby
p Gem.ruby == RbConfig.ruby
p Gem.respond_to?(:ruby)
