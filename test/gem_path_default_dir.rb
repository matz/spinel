# Gem.path and Gem.default_dir, as ActiveSupport::BacktraceCleaner builds
# its gem filter from them. A compiled program has no gem directory, so
# the values here are an empty list and an empty String.
p Gem.path.class, Gem.default_dir.class
dirs = (Gem.path | [Gem.default_dir]).map { |d| Regexp.escape(d) }
re = %r{\A(#{dirs.join("|")})/(bundler/)?gems/([^/]+)-([\w.]+)/(.*)}
p re.match?("#{Gem.default_dir}/gems/foo-1.0/lib/foo.rb")
p re.match?("app/models/user.rb")
