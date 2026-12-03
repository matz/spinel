# A require of `File.join(dir, "kinds", "#{t}_kind")` (aasm's
# require_persistence) may run only a file whose path has "kinds/" before a
# tail of "_kind". m.rb and c.rb are no such file, so they keep their places
# in the load order: C's `include M` names M where it runs, and M's
# `self.included` fires, as in CRuby (Spinel dropped it: every file after
# such a require had no place, and M none where C's include runs).
module Kinds
  def self.load_kind(t)
    require File.join(File.dirname(File.expand_path("x", __dir__)), "require_file_join_pattern_keeps_load_order", "kinds", "#{t}_kind")
  end
end
require_relative "require_file_join_pattern_keeps_load_order/kinds/plain_kind"
require_relative "require_file_join_pattern_keeps_load_order/m"
require_relative "require_file_join_pattern_keeps_load_order/c"
p Kinds.load_kind("plain"), PlainKind.name
