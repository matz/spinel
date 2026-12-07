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

# Mid-body require_relative: visibility replay and guard execution order,
# plus enclosing-class def after a nested class ::String guard.
class String
  def sp_cross_md_seed
    "seed"
  end

  require_relative "builtin_method_defined_cross_file_lib3"

  def sp_cross_md_vis
    "pub_from_main"
  end

  unless method_defined?(:sp_cross_md_vis)
    def sp_cross_md_vis
      "fallback_should_not_run"
    end
  end

  unless method_defined?(:sp_cross_md_choice)
    def sp_cross_md_choice
      "choice_from_main"
    end
  end

  class ::String
    unless method_defined?(:sp_cross_md_future)
      def sp_cross_md_selected
        "nested_ran"
      end
    end
  end

  def sp_cross_md_future
    "defined_later"
  end
end

puts "x".sp_cross_md_vis
puts "x".sp_cross_md_choice
puts "x".sp_cross_md_selected
