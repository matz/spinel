class String
  require_relative "builtin_method_defined_cross_file_inner"
  private def sp_cross_md_nested_vis
    "priv_from_outer"
  end
end
