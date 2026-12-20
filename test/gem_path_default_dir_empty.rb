# spinel: not-cruby -- a compiled program has no gem directory; CRuby answers its installed gem paths
# Gem.path and Gem.default_dir are empty in a compiled program (builtins/gem.rb).
p Gem.path, Gem.default_dir
p Gem.path.empty?, Gem.default_dir.empty?
