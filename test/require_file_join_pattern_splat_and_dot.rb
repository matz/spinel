# File.join requires whose candidates must keep their target: an empty splat
# joins no part (`File.join(dir, "plain_kind", *[])` names dir/plain_kind,
# with no '/' after it); a "." segment, a ".." that climbs out of a literal
# before a gap, a doubled '/', and a gap that holds "../" are all gone from
# the path the require resolves. Each require runs ahead of the file's static require below, so a
# candidate set that left the file out raises LoadError.
def load_parts(parts) = require File.join(__dir__, "require_file_join_pattern_splat_and_dot", "plain_kind", *parts)
def load_dot(t) = require File.join(__dir__, "require_file_join_pattern_splat_and_dot", ".", "#{t}_kind")
def load_slash(t) = require File.join(__dir__, "require_file_join_pattern_splat_and_dot", "#{t}", "//third_kind")
def load_up(part) = require File.join(__dir__, "discard", part, "..", "..", "require_file_join_pattern_splat_and_dot", "fourth_kind")
def load_climb(part) = require File.join(__dir__, "discard", "#{part}_kind")
p load_parts([]), load_dot("other"), load_slash(""), load_up("x"), load_climb("../require_file_join_pattern_splat_and_dot/fifth")
require_relative "require_file_join_pattern_splat_and_dot/plain_kind" if ARGV.size > 5
require_relative "require_file_join_pattern_splat_and_dot/other_kind" if ARGV.size > 5
require_relative "require_file_join_pattern_splat_and_dot/third_kind" if ARGV.size > 5
require_relative "require_file_join_pattern_splat_and_dot/fourth_kind" if ARGV.size > 5
require_relative "require_file_join_pattern_splat_and_dot/fifth_kind" if ARGV.size > 5
p PlainKind.name, OtherKind.name, ThirdKind.name, FourthKind.name, FifthKind.name
