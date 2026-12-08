# Required inside an open class String body in main:
# 1. privately defines :sp_cross_md_vis (before main publicly redefines it)
# 2. guards :sp_cross_md_choice behind :sp_cross_md_seed (already defined in main)
class String
  private
  def sp_cross_md_vis
    "priv_from_lib3"
  end

  public
  unless method_defined?(:sp_cross_md_seed)
    def sp_cross_md_choice
      "choice_from_lib3"
    end
  end
end
