# Unread pure constant initializations in top-level and class/module bodies
# emit neither their runtime assignment nor their static slot / GC mark /
# regex / symbol runtime; live constants and side-effecting initializers stay
# (#10592).
# absent: cst_ARR cst_HASH cst_RE cst_BASE cst_DERIVED cst_PATH_C cst_DEAD_ONLY cst_SMALL_MUL cst_STR_FRZ sp_re_pat_[[:alnum:]_]* sp_sym_to_s sp_mark_user_globals
# present: cst_LIVE cst_SE
class NeverRef
  ARR = [1, 2, 3]
  HASH = { a: 1, b: "two" }.freeze
  RE = /foo\d+/i
  BASE = "one"
  DERIVED = [BASE, "two"].freeze
  SMALL_MUL = 1000 * 1000
  STR_FRZ = "abc".freeze
  DEAD_ONLY = %w[a b c].freeze
  def dead_reader
    DEAD_ONLY.size
  end
end

module PathTarget
end
PathTarget::PATH_C = [4, 5, 6].freeze

def record_side_effect
  puts "side-effect"
  42
end

SE = record_side_effect
LIVE = 10
puts LIVE + 1
