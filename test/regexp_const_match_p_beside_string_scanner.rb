# A Regexp constant's match? did not compile where the constant is held boxed
# (a constant of the same name in a file a dead branch loads has another
# type) and StringScanner is loaded: its match? answers a length, so the call
# is held boxed, and the Regexp's answer was not.
require 'strscan'
module Slug
  FORMAT = /\A[a-z]+\z/
  module_function
  def valid?(slug) = FORMAT.match?(slug.to_s)
  def at?(slug, pos) = FORMAT.match?(slug.to_s, pos)
end
if defined?(SLUG_OTHER)
  require_relative 'regexp_const_match_p_beside_string_scanner/other'
end
p StringScanner.new("ab").match?(/a/)
p Slug.valid?("a"), Slug.valid?("A"), Slug.valid?(nil)
p Slug.at?("abc", 0), Slug.at?("abc", 1)
