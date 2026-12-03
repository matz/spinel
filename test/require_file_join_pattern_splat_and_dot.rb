# Two File.join requires whose candidates must keep their target: an empty
# splat joins no part (`File.join(dir, "plain_kind", *[])` names
# dir/plain_kind, with no '/' after it), and a "." segment is gone from the
# path the require resolves. Each require runs ahead of the file's static
# require below, so a candidate set that left the file out raises LoadError.
def load_parts(parts) = require File.join(__dir__, "require_file_join_pattern_splat_and_dot", "plain_kind", *parts)
def load_dot(t) = require File.join(__dir__, "require_file_join_pattern_splat_and_dot", ".", "#{t}_kind")
p load_parts([]), load_dot("other")
require_relative "require_file_join_pattern_splat_and_dot/plain_kind" if ARGV.size > 5
require_relative "require_file_join_pattern_splat_and_dot/other_kind" if ARGV.size > 5
p PlainKind.name, OtherKind.name
