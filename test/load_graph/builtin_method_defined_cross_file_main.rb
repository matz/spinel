# Builtin reopening `unless method_defined?` must follow cross-file load order:
# files required before the guard count; files required after do not.
require_relative "builtin_method_defined_cross_file_lib"

class String
  unless method_defined?(:sp_cross_md_a)
    def sp_cross_md_a
      "from_main"
    end
  end

  unless method_defined?(:sp_cross_md_b)
    def sp_cross_md_b
      "from_main_b"
    end
  end

  unless method_defined?(:sp_cross_md_chain)
    def sp_cross_md_chain
      "chain_from_main"
    end
  end

  unless method_defined?(:sp_cross_md_after)
    def sp_cross_md_before_lib2
      "ran_before_lib2"
    end
  end
end

require_relative "builtin_method_defined_cross_file_lib2"

puts "x".sp_cross_md_a
puts "x".sp_cross_md_b
puts "x".sp_cross_md_chain
puts "x".sp_cross_md_before_lib2
puts "x".sp_cross_md_after
