#!/usr/bin/env ruby
# The functions Spinel's C API headers declare that are on neither of the
# recorder's host lists (tools/cext-record.rb HOST_CLOSED_API and
# HOST_OPEN_API). Such a function opens an extension's host as any unlisted
# one does, which is safe but slow: the check asks for each new function to
# be put on the list it belongs to. Exits 1 when one is on neither, or on both.
require_relative "cext-record"

root = File.expand_path("..", __dir__)
headers = [File.join(root, "include/ruby.h"), *Dir[File.join(root, "include/ruby/*.h")]].sort
declared = headers.flat_map do |h|
  File.read(h).scan(/^[A-Za-z_][A-Za-z0-9_ \*]*?\b((?:rb|ruby|sp)_[a-z0-9_]+)\s*\(/).flatten
end.uniq.sort
closed = CextRecord::HOST_CLOSED_API
open = CextRecord::HOST_OPEN_API
both = closed & open
neither = declared - closed - open - CextRecord::HOST_API_TYPES
puts "cext-host-api-check: #{declared.size} functions, #{closed.size} closed, #{open.size} open"
puts "on both lists: #{both.join(' ')}" unless both.empty?
puts "on neither list: #{neither.join(' ')}" unless neither.empty?
exit(both.empty? && neither.empty? ? 0 : 1)
