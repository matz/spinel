# The installation directory and the search path can differ.
default = Gem.default_dir
p default.class, default.empty?
p Gem.path.include?(default), Gem.dir == default unless ENV["GEM_HOME"] || ENV["GEM_PATH"]
ENV["GEM_HOME"] = "/some/where"
Gem.clear_paths if Gem.respond_to?(:clear_paths)
p Gem.dir, Gem.default_dir == default
