# The sqlite3 extension asks respond_to? with a block forwarded, beside the
# date package, which defines a private method more than once.
require "sqlite3"
require "date"

p Date.new(2026, 1, 2).to_s
p DateTime.new(2026, 1, 2, 3, 4).min
