# Isolated fixture (no top-level include/prepend into Object) covering:
# 1. A builtin method_defined? guard inside a lambda runs at call time, not creation time.
# 2. A pending class_eval string that exposes an implicitly-private method via `public`.

sp_lam_md_deferred = -> {
  class String
    unless method_defined?(:sp_lam_md_later_def)
      def sp_lam_md_later_def
        "wrong_lambda_guard"
      end
    end
  end
}
class String
  def sp_lam_md_later_def
    "from_later_def"
  end
end
sp_lam_md_deferred.call
puts "x".sp_lam_md_later_def

$sp_ce_pub_result = "skipped"
class Hash
  class_eval "def initialize_clone(*); end; public :initialize_clone"
  unless method_defined?(:initialize_clone)
    $sp_ce_pub_result = "wrong_kept"
  end
end
puts $sp_ce_pub_result

# Undef-only initialize hooks and builtin-owned own-only queries via runtime class values.
class String
  undef_method :initialize_clone
end
class SpInitOwnPlain; end
k_str = String
k_plain = SpInitOwnPlain
p [
  k_str.private_method_defined?(:initialize_clone),
  k_str.private_method_defined?(:initialize, false),
  k_plain.private_method_defined?(:initialize),
  k_plain.private_method_defined?(:initialize, false),
]
