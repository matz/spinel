# A program's own file whose path ends in packages/pty/pty.rb is not the
# bundled pty package: its spawn with a block is its own spawn
require_relative "pty_lookalike_package_path/packages/pty/pty"
p Custom.spawn { |x| x }
